#include "ui/pack-switcher.hpp"

#include "packs/pack-window.hpp"
#include "ui/alarm.hpp"
#include "ui/text.hpp"
#include "ui/tokens.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QDockWidget>
#include <QFont>
#include <QFontMetrics>
#include <QVariant>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPalette>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <iterator>

namespace laycue::ui {

namespace {

QDockWidget *dockAround(QWidget *w)
{
	for (QWidget *p = w; p; p = p->parentWidget()) {
		if (auto *d = qobject_cast<QDockWidget *>(p))
			return d;
	}
	return nullptr;
}

constexpr int kHeader = 30; // the Laycue mark and name
constexpr int kChips = 48;  // the row of panels: a small picture with its name under it
constexpr int kHeight = kHeader + kChips;

// The panels in the order a service uses them, and the picture each one gets.
int placeOf(const QString &dockId)
{
	static const char *const order[] = {"scenes", "lyrics", "scripture", "titles", "slides", "clock", "network"};
	for (int i = 0; i < int(std::size(order)); ++i) {
		if (dockId.contains(QLatin1String(order[i]), Qt::CaseInsensitive))
			return i;
	}
	return 0; // the Scenes panel came first and is just called "laycue"
}

// A simple line picture, 18 by 18.
void drawGlyph(QPainter &p, const QPointF &centre, int which, const QColor &colour)
{
	p.save();
	p.translate(centre);
	p.setPen(QPen(colour, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);
	switch (which) {
	case 0: // scenes: a picture split in two
		p.drawRoundedRect(QRectF(-9, -6.5, 18, 13), 2, 2);
		p.drawLine(QPointF(2, -6.5), QPointF(2, 6.5));
		break;
	case 1: // songs: a pair of notes
		p.drawLine(QPointF(-4, 5), QPointF(-4, -6));
		p.drawLine(QPointF(7, 3), QPointF(7, -8));
		p.drawLine(QPointF(-4, -6), QPointF(7, -8));
		p.setBrush(colour);
		p.drawEllipse(QPointF(-6, 5), 2.4, 1.9);
		p.drawEllipse(QPointF(5, 3), 2.4, 1.9);
		break;
	case 2: { // Bible: an open book
		QPainterPath book;
		book.moveTo(0, -5);
		book.quadTo(-4.5, -8.5, -9, -6.5);
		book.lineTo(-9, 5);
		book.quadTo(-4.5, 3, 0, 6.5);
		book.quadTo(4.5, 3, 9, 5);
		book.lineTo(9, -6.5);
		book.quadTo(4.5, -8.5, 0, -5);
		book.lineTo(0, 6.5);
		p.drawPath(book);
		break;
	}
	case 3: // names: a person beside a name line
		p.drawEllipse(QPointF(-5, -3.5), 3, 3);
		p.drawArc(QRectF(-10, 1, 10, 11), 0, 180 * 16);
		p.drawLine(QPointF(3, -2), QPointF(9, -2));
		p.drawLine(QPointF(3, 3), QPointF(8, 3));
		break;
	case 4: // slides: a screen on a stand
		p.drawRoundedRect(QRectF(-9, -7.5, 18, 11), 1.5, 1.5);
		p.drawLine(QPointF(0, 3.5), QPointF(0, 7.5));
		p.drawLine(QPointF(-4, 7.5), QPointF(4, 7.5));
		break;
	case 5: // timer
		p.drawEllipse(QPointF(0, 0), 8, 8);
		p.drawLine(QPointF(0, 0), QPointF(0, -4.5));
		p.drawLine(QPointF(0, 0), QPointF(3.5, 2));
		break;
	default: // stream: a dot sending waves
		p.setBrush(colour);
		p.drawEllipse(QPointF(0, 0), 1.7, 1.7);
		p.setBrush(Qt::NoBrush);
		for (const double r : {5.0, 8.8}) {
			p.drawArc(QRectF(-r, -r, 2 * r, 2 * r), -45 * 16, 90 * 16);
			p.drawArc(QRectF(-r, -r, 2 * r, 2 * r), 135 * 16, 90 * 16);
		}
		break;
	}
	p.restore();
}

} // namespace

PackSwitcher::PackSwitcher(QWidget *parent) : QWidget(parent)
{
	setFixedHeight(kHeight);
	setCursor(Qt::PointingHandCursor);
	setMouseTracking(true);
	const bool darkTheme = palette().color(QPalette::Window).lightness() < 128;
	char *path = obs_module_file(darkTheme ? "brand/laycue-mark-on-dark.png" : "brand/laycue-mark-on-light.png");
	if (path) {
		mark_ = QPixmap(QString::fromUtf8(path));
		bfree(path);
	}
	setAccessibleName(QStringLiteral("Laycue"));
}

QSize PackSwitcher::sizeHint() const
{
	return QSize(200, kHeight);
}

void PackSwitcher::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	layoutChips();
}

void PackSwitcher::layoutChips()
{
	// Every Laycue dock lives under OBS's main window; find them by the marker the menu code sets.
	chips_.clear();
	QWidget *self = dockAround(this);
	auto *window = qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
	if (!window)
		return;
	for (QDockWidget *dock : window->findChildren<QDockWidget *>()) {
		const QVariant name = dock->property("laycuePackName");
		if (!name.isValid() || !dock->widget())
			continue;
		chips_.push_back({name.toString(), dock->widget(), QRect(), dock == self, placeOf(dock->objectName())});
	}
	std::sort(chips_.begin(), chips_.end(), [](const Chip &a, const Chip &b) { return a.place < b.place; });
	// Every panel gets the same room, so the row fits a slim dock and nothing moves when one is chosen.
	const int count = std::max(1, int(chips_.size()));
	const double each = std::min(74.0, double(width() - 2 * size::shadowMargin) / count);
	for (int i = 0; i < int(chips_.size()); ++i)
		chips_[size_t(i)].rect = QRect(int(size::shadowMargin + i * each), kHeader, int(each) - 2, kChips);
	update();
}

void PackSwitcher::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	// The Laycue mark and name.
	int x = size::shadowMargin + 4;
	if (!mark_.isNull()) {
		const int h = 22;
		const int w = mark_.height() > 0 ? mark_.width() * h / mark_.height() : h;
		p.drawPixmap(QRect(x, (kHeader - h) / 2, w, h), mark_);
		x += w + 8;
	}
	QFont title = this->font();
	title.setPixelSize(17);
	title.setWeight(QFont::Bold);
	p.setFont(title);
	p.setPen(color::cream);
	p.drawText(QRect(x, 0, width() - x, kHeader), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Laycue"));
	// Smaller names on a slim dock, so they are never cut off.
	const bool tight = !chips_.empty() && chips_.front().rect.width() < 50;
	QFont font = uiFont(tight ? 10 : 11, 600);
	p.setFont(font);
	for (const Chip &chip : chips_) {
		if (chip.current) {
			p.setPen(Qt::NoPen);
			p.setBrush(color::control);
			p.drawRoundedRect(chip.rect, 8, 8);
		} else if (chip.rect.contains(hover_)) {
			p.setPen(Qt::NoPen);
			p.setBrush(color::graphiteHover);
			p.drawRoundedRect(chip.rect, 8, 8);
		}
		const QColor ink = chip.current ? color::cream : color::textSecondary;
		drawGlyph(p, QPointF(chip.rect.center().x() + 0.5, chip.rect.top() + 17), chip.place, ink);
		p.setPen(ink);
		p.drawText(chip.rect.adjusted(-4, 29, 4, -3), Qt::AlignCenter, chip.name);
	}
	const QRect themes = themesRect();
	p.setPen(themes.contains(hover_) ? color::cream : color::textSecondary);
	p.setFont(uiFont(12, 600));
	p.drawText(themes.adjusted(0, 0, -2, 0), Qt::AlignVCenter | Qt::AlignRight, themesText());
}

QString PackSwitcher::themesText() const
{
	return lt("Laycue.Packs.Button");
}

QRect PackSwitcher::themesRect() const
{
	const int w = QFontMetrics(uiFont(12, 600)).horizontalAdvance(themesText()) + 12;
	return QRect(width() - w - size::shadowMargin, 0, w, kHeader);
}

void PackSwitcher::mouseMoveEvent(QMouseEvent *event)
{
	hover_ = event->pos();
	update();
}

void PackSwitcher::leaveEvent(QEvent *event)
{
	QWidget::leaveEvent(event);
	hover_ = QPoint(-1, -1);
	update();
}

void PackSwitcher::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	layoutChips();
}

void PackSwitcher::mousePressEvent(QMouseEvent *event)
{
	try {
		if (themesRect().contains(event->pos())) {
			packs::openPackWindow();
			return;
		}
		for (const Chip &chip : chips_) {
			if (!chip.rect.contains(event->pos()) || chip.current || !chip.content)
				continue;
			QDockWidget *target = dockAround(chip.content);
			QDockWidget *self = dockAround(this);
			auto *window =
				qobject_cast<QMainWindow *>(static_cast<QWidget *>(obs_frontend_get_main_window()));
			if (!target || !self || !window)
				return;
			if (target->isVisible()) {
				// Already open somewhere (the operator put it there): just bring it forward.
				target->raise();
				target->activateWindow();
				return;
			}
			// Not open: it takes this panel's exact place, so there is no new window and no new tab.
			if (self->isFloating()) {
				target->setFloating(true);
				target->resize(self->size());
				target->move(self->pos());
			} else {
				target->setFloating(false); // it may have been floating when it was last closed
				window->tabifyDockWidget(self, target);
			}
			target->show();
			target->raise();
			QPointer<QDockWidget> leaving(self);
			// Hidden after the click is handled; a hidden panel leaves the tab group, so no tab bar appears.
			QTimer::singleShot(0, target, [leaving]() {
				if (leaving)
					leaving->hide();
			});
			return;
		}
	} catch (...) {
		blog(LOG_ERROR, "Laycue: could not switch panels");
	}
}

QWidget *packHeader(QWidget *parent)
{
	auto *strip = new QWidget(parent);
	auto *v = new QVBoxLayout(strip);
	v->setContentsMargins(size::margin - size::shadowMargin, 6, size::margin - size::shadowMargin, 2);
	v->setSpacing(0);
	v->addWidget(alarmStrip(strip)); // hidden unless something needs the operator now
	v->addWidget(new PackSwitcher(strip));
	return strip;
}

} // namespace laycue::ui

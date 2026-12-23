#include "ui/look-gallery.hpp"

#include "ui/tokens.hpp"

#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace laycue::ui {

namespace {
constexpr int kGap = 10;
constexpr int kName = 20;
constexpr int kNote = 32;
constexpr int kFrame = 3; // the ring around the chosen one
} // namespace

LookGallery::LookGallery(int minWidth, double aspect, QWidget *parent)
	: QWidget(parent),
	  minWidth_(minWidth),
	  aspect_(aspect)
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Preferred);
	policy.setHeightForWidth(true);
	setSizePolicy(policy);
	drawTimer_.setInterval(0);
	connect(&drawTimer_, &QTimer::timeout, this, &LookGallery::drawNext);
}

void LookGallery::setItems(const QList<Item> &items)
{
	cells_.clear();
	for (const Item &item : items)
		cells_.append({item, QImage(), false});
	hovered_ = -1;
	updateGeometry();
	update();
}

void LookGallery::setCurrent(const QString &id)
{
	current_ = id;
	update();
}

QRect LookGallery::currentRect() const
{
	for (int i = 0; i < cells_.size(); ++i) {
		if (cells_[i].item.id == current_)
			return cellRect(i, width());
	}
	return QRect();
}

void LookGallery::redraw(const QString &id)
{
	for (Cell &cell : cells_) {
		if (cell.item.id == id)
			cell.drawn = false; // the old picture stays until the new one is ready
	}
	update();
}

int LookGallery::columns(int width) const
{
	return std::max(1, (width + kGap) / (minWidth_ + kGap));
}

int LookGallery::textHeight() const
{
	const bool notes =
		std::any_of(cells_.begin(), cells_.end(), [](const Cell &c) { return !c.item.note.isEmpty(); });
	return kName + (notes ? kNote : 0);
}

QRect LookGallery::cellRect(int index, int width) const
{
	const int cols = columns(width);
	const double w = double(width - (cols - 1) * kGap) / cols;
	const int h = int(std::lround(w / aspect_)) + textHeight();
	return QRect(int(std::lround((index % cols) * (w + kGap))), (index / cols) * (h + kGap), int(w), h);
}

QRect LookGallery::pictureRect(const QRect &cell) const
{
	return QRect(cell.left(), cell.top(), cell.width(), cell.height() - textHeight())
		.adjusted(kFrame, kFrame, -kFrame, -kFrame);
}

int LookGallery::heightForWidth(int width) const
{
	return cells_.isEmpty() ? 0 : cellRect(int(cells_.size()) - 1, std::max(width, 80)).bottom() + 1;
}

QSize LookGallery::sizeHint() const
{
	const int w = std::max(width(), minWidth_ * 2 + kGap);
	return {minWidth_ * 2 + kGap, heightForWidth(w)};
}

QSize LookGallery::minimumSizeHint() const
{
	return {minWidth_, 0};
}

int LookGallery::at(const QPoint &pos) const
{
	for (int i = 0; i < cells_.size(); ++i) {
		if (cellRect(i, width()).contains(pos))
			return i;
	}
	return -1;
}

// One picture per turn of the event loop, the visible ones first.
void LookGallery::drawNext()
{
	const QRect seen = visibleRegion().boundingRect();
	for (int i = 0; i < cells_.size(); ++i) {
		Cell &cell = cells_[i];
		const QRect where = cellRect(i, width());
		if (cell.drawn || !where.intersects(seen))
			continue;
		cell.drawn = true;
		try {
			const QSize size = pictureRect(where).size() * devicePixelRatioF();
			if (cell.item.draw && !size.isEmpty())
				cell.picture = cell.item.draw(size);
		} catch (...) {
			cell.picture = QImage(); // the name still shows
		}
		update(where);
		return;
	}
	drawTimer_.stop();
}

void LookGallery::paintEvent(QPaintEvent *event)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	bool missing = false;
	for (int i = 0; i < cells_.size(); ++i) {
		const QRect cell = cellRect(i, width());
		if (!cell.intersects(event->rect()))
			continue;
		const Cell &c = cells_[i];
		missing = missing || !c.drawn;
		const QRect picture = pictureRect(cell);
		const bool on = c.item.id == current_;
		QPainterPath round;
		round.addRoundedRect(picture, size::radius - 2, size::radius - 2);
		p.fillPath(round, color::recess);
		if (!c.picture.isNull()) {
			p.save();
			p.setClipPath(round);
			p.drawImage(picture, c.picture);
			p.restore();
		}
		if (on || i == hovered_ || (hasFocus() && on)) {
			p.setBrush(Qt::NoBrush);
			p.setPen(QPen(on ? color::cream : color::lineStrong, on ? 2 : 1));
			p.drawRoundedRect(QRectF(picture).adjusted(-1.5, -1.5, 1.5, 1.5), size::radius, size::radius);
		}
		QRect text(picture.left(), picture.bottom() + 3, picture.width(), kName - 2);
		p.setFont(uiFont(12, on ? 700 : 500));
		p.setPen(on || i == hovered_ ? color::cream : color::textSecondary);
		p.drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
			   QFontMetrics(p.font()).elidedText(c.item.name, Qt::ElideRight, text.width()));
		if (!c.item.note.isEmpty()) {
			p.setFont(uiFont(11, 400));
			p.setPen(color::textTertiary);
			p.drawText(QRect(text.left(), text.bottom(), text.width(), kNote),
				   Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, c.item.note);
		}
	}
	if (missing && !drawTimer_.isActive())
		drawTimer_.start();
}

void LookGallery::choose(int index)
{
	if (index < 0 || index >= cells_.size())
		return;
	current_ = cells_[index].item.id;
	update();
	emit chosen(current_);
}

void LookGallery::mouseMoveEvent(QMouseEvent *event)
{
	const int now = at(event->pos());
	if (now != hovered_) {
		hovered_ = now;
		setCursor(now >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
		update();
	}
}

void LookGallery::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton)
		choose(at(event->pos()));
}

void LookGallery::mouseDoubleClickEvent(QMouseEvent *event)
{
	const int index = at(event->pos());
	if (index >= 0)
		emit opened(cells_[index].item.id);
}

void LookGallery::leaveEvent(QEvent *event)
{
	QWidget::leaveEvent(event);
	hovered_ = -1;
	update();
}

void LookGallery::keyPressEvent(QKeyEvent *event)
{
	int index = -1;
	for (int i = 0; i < cells_.size(); ++i) {
		if (cells_[i].item.id == current_)
			index = i;
	}
	const int cols = columns(width());
	int next = index;
	switch (event->key()) {
	case Qt::Key_Left:
		next = index - 1;
		break;
	case Qt::Key_Right:
		next = index + 1;
		break;
	case Qt::Key_Up:
		next = index - cols;
		break;
	case Qt::Key_Down:
		next = index + cols;
		break;
	default:
		QWidget::keyPressEvent(event);
		return;
	}
	if (next >= 0 && next < cells_.size())
		choose(next);
}

void LookGallery::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (event->oldSize().width() != event->size().width())
		updateGeometry();
}

bool LookGallery::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip) {
		const auto *help = static_cast<QHelpEvent *>(event);
		const int index = at(help->pos());
		if (index >= 0)
			QToolTip::showText(help->globalPos(), cells_[index].item.name, this);
		else
			QToolTip::hideText();
		return true;
	}
	return QWidget::event(event);
}

} // namespace laycue::ui

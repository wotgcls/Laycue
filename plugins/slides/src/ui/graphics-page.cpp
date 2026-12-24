#include "ui/graphics-page.hpp"

#include "core/graphic-place.hpp"
#include "motion/logo-motion.hpp"
#include "obs/service-graphics.hpp"
#include "ui/controls.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/text.hpp"
#include "ui/tokens.hpp"

#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QVBoxLayout>

namespace laycue::present {

using namespace laycue::ui;
using namespace laycue::ui::page;

namespace {

constexpr const char *kPlaces[] = {"Laycue.Present.PlaceFull", "Laycue.Present.PlaceTopLeft",
				   "Laycue.Present.PlaceTopRight", "Laycue.Present.PlaceBottomLeft",
				   "Laycue.Present.PlaceBottomRight"};
constexpr const char *kSizes[] = {"Laycue.Present.SizeSmall", "Laycue.Present.SizeMedium", "Laycue.Present.SizeLarge"};

constexpr const char *kMotions[] = {"Laycue.Present.MotionStill", "Laycue.Present.MotionSwipe",
				    "Laycue.Present.MotionTurn", "Laycue.Present.MotionBlinds"};
// The order they are offered in.
constexpr motion::LogoMotion kMotionOrder[] = {motion::LogoMotion::Still, motion::LogoMotion::Blinds,
					       motion::LogoMotion::Swipe, motion::LogoMotion::Turn};

// A small picture of the canvas with the graphic where it will sit.
class PlacePicture : public QWidget {
public:
	PlacePicture(const Graphic &g, QWidget *parent) : QWidget(parent), g_(g)
	{
		setFixedSize(96, 54);
		if (!g.moving) {
			QImageReader reader(QString::fromStdString(g.file));
			const QSize size = reader.size();
			if (size.width() > 384 || size.height() > 216)
				reader.setScaledSize(size.scaled(384, 216, Qt::KeepAspectRatio));
			picture_ = reader.read();
		}
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		p.setPen(Qt::NoPen);
		p.setBrush(color::recess);
		p.drawRoundedRect(rect(), 6, 6);
		const GraphicBox b = graphicBox(g_.place, g_.size, width(), height());
		const QRectF box(b.x, b.y, b.width, b.height);
		if (picture_.isNull()) { // a moving one, or a file that is gone
			p.setBrush(color::overlay);
			const QPointF c = box.center();
			p.drawPolygon(QPolygonF({c + QPointF(-4, -5), c + QPointF(6, 0), c + QPointF(-4, 5)}));
			return;
		}
		const QSizeF fitted = QSizeF(picture_.size()).scaled(box.size(), Qt::KeepAspectRatio);
		QPointF at = box.center() - QPointF(fitted.width() / 2, fitted.height() / 2);
		if (g_.place != int(Place::FullFrame)) {
			at.setX(g_.place == int(Place::TopLeft) || g_.place == int(Place::BottomLeft)
					? box.left()
					: box.right() - fitted.width());
			at.setY(g_.place == int(Place::TopLeft) || g_.place == int(Place::TopRight)
					? box.top()
					: box.bottom() - fitted.height());
		}
		p.drawImage(QRectF(at, fitted), picture_);
	}

private:
	Graphic g_;
	QImage picture_;
};

} // namespace

GraphicsPage::GraphicsPage(QWidget *parent) : QWidget(parent)
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(8, 8, 8, 12);
	v->setSpacing(size::gapSmall + 2);
	v->addWidget(label(this, lt("Laycue.Present.GraphicsHint"), 13, 400, color::textSecondary));
	auto *addButton = button(this, lt("Laycue.Present.AddGraphic"), "laycueSecondary");
	connect(addButton, &QAbstractButton::clicked, this, &GraphicsPage::choose);
	auto *addRow = new QHBoxLayout(); // as wide as the cards, whose soft shadow takes some room
	addRow->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	addRow->addWidget(addButton);
	v->addLayout(addRow);
	auto *box = new QWidget(this);
	cards_ = new QVBoxLayout(box);
	cards_->setContentsMargins(0, 0, 0, 0);
	cards_->setSpacing(size::gapSmall);
	v->addWidget(box);
	v->addStretch(1);
	poll_.setInterval(1000); // the operator may also use the eye icon, or rename the source
	connect(&poll_, &QTimer::timeout, this, &GraphicsPage::refresh);
	poll_.start();
}

bool GraphicsPage::accepts(const QString &file)
{
	const QString e = QFileInfo(file).suffix().toLower();
	return e == QLatin1String("gif") || e == QLatin1String("webm") || e == QLatin1String("mov") ||
	       e == QLatin1String("mp4");
}

void GraphicsPage::choose()
{
	add(QFileDialog::getOpenFileNames(this, lt("Laycue.Present.AddGraphic"), QString(),
					  lt("Laycue.Present.GraphicFiles")));
}

void GraphicsPage::add(const QStringList &files)
{
	for (const QString &f : files) {
		const QSize size = QImageReader(f).size();
		const bool full = looksFullScreen(size.width(), size.height());
		const std::string made = addGraphic(f.toStdString(), QFileInfo(f).completeBaseName().toStdString(),
						    int(full ? Place::FullFrame : Place::TopRight), false);
		if (!made.empty() && accepts(f)) { // a video's size is only known once OBS has opened it
			QTimer::singleShot(1200, this, [made]() {
				if (coversScreen(made))
					placeGraphic(made, int(Place::FullFrame), int(GraphicSize::Medium));
			});
		}
		emit message(made.empty() ? lt("Laycue.Present.NoScene")
					  : lt("Laycue.Present.GraphicAdded").arg(QString::fromStdString(made)));
	}
	refresh();
}

void GraphicsPage::refresh()
{
	if (!isVisible() && !shape_.isNull())
		return;
	const std::vector<Graphic> list = graphics();
	QString shape = QStringLiteral("|");
	for (const Graphic &g : list)
		shape += QStringLiteral("%1/%2/%3/%4/%5/%6/%7|")
				 .arg(QString::fromStdString(g.source), QString::fromStdString(g.file))
				 .arg(g.place)
				 .arg(g.size)
				 .arg(g.everywhere)
				 .arg(g.on)
				 .arg(g.motion);
	if (shape == shape_)
		return;
	shape_ = shape;
	rebuild(list);
}

void GraphicsPage::rebuild(const std::vector<Graphic> &list)
{
	clear(cards_);
	for (const Graphic &g : list)
		addCard(g);
}

void GraphicsPage::addCard(const Graphic &g)
{
	auto *card = new Surface(1, cards_->parentWidget());
	auto *v = new QVBoxLayout(card);
	card->setPadding(12, 10, 12, 10);
	v->setSpacing(size::gapSmall);
	const std::string source = g.source;

	auto *top = new QHBoxLayout();
	top->setSpacing(size::gapSmall + 2);
	top->addWidget(new PlacePicture(g, card));
	top->addWidget(innerLabel(card, QString::fromStdString(g.source), 13, 600, color::cream), 1);
	auto *on = new Switch(card);
	on->setOn(g.on);
	on->setAccessibleName(lt("Laycue.Present.GraphicOn").arg(QString::fromStdString(g.source)));
	connect(on, &QAbstractButton::toggled, this, [source](bool value) { setGraphicOn(source, value); });
	top->addWidget(on);
	v->addLayout(top);

	auto *row = new QHBoxLayout();
	row->setSpacing(size::gapSmall);
	auto *place = button(card, lt(kPlaces[std::clamp(g.place, 0, int(Place::Count) - 1)]), "laycueSecondary");
	place->setToolTip(lt("Laycue.Present.Place"));
	connect(place, &QAbstractButton::clicked, this, [this, g, place]() {
		QMenu menu(this);
		for (int i = 0; i < int(Place::Count); ++i) {
			QAction *a = menu.addAction(lt(kPlaces[i]));
			a->setData(i);
			a->setCheckable(true);
			a->setChecked(i == g.place);
		}
		if (g.place != int(Place::FullFrame)) {
			menu.addSeparator();
			for (int i = 0; i < int(GraphicSize::Count); ++i) {
				QAction *a = menu.addAction(lt(kSizes[i]));
				a->setData(100 + i);
				a->setCheckable(true);
				a->setChecked(i == g.size);
			}
		}
		const QAction *picked = menu.exec(place->mapToGlobal(QPoint(0, place->height())));
		if (!picked)
			return;
		const int value = picked->data().toInt();
		placeGraphic(g.source, value >= 100 ? g.place : value, value >= 100 ? value - 100 : g.size);
		refresh();
	});
	row->addWidget(place);
	if (!g.moving) {
		const int count = int(motion::LogoMotion::Count);
		auto *move = button(card, lt(kMotions[std::clamp(g.motion, 0, count - 1)]), "laycueSecondary");
		move->setToolTip(lt("Laycue.Present.Motion"));
		connect(move, &QAbstractButton::clicked, this, [this, g, move]() {
			QMenu menu(this);
			for (const motion::LogoMotion kind : kMotionOrder) {
				const int i = int(kind);
				if (i == int(motion::LogoMotion::Turn) && g.place == int(Place::FullFrame))
					continue; // a whole screen does not turn
				QAction *a = menu.addAction(lt(kMotions[i]));
				a->setData(i);
				a->setCheckable(true);
				a->setChecked(i == g.motion);
			}
			if (const QAction *picked = menu.exec(move->mapToGlobal(QPoint(0, move->height())))) {
				setGraphicMotion(g.source, picked->data().toInt());
				refresh();
			}
		});
		row->addWidget(move);
	}
	row->addStretch(1);
	auto *remove = button(card, lt("Laycue.Present.Remove"), "laycueLink");
	connect(remove, &QAbstractButton::clicked, this, [this, source]() {
		if (QMessageBox::question(this, lt("Laycue.Present.Remove"),
					  lt("Laycue.Present.RemoveGraphicAsk").arg(QString::fromStdString(source))) !=
		    QMessageBox::Yes)
			return;
		removeGraphic(source);
		QTimer::singleShot(50, this, &GraphicsPage::refresh);
	});
	row->addWidget(remove);
	v->addLayout(row);

	auto *every = new QHBoxLayout();
	every->setSpacing(size::gapSmall);
	auto *everySwitch = new Switch(card);
	everySwitch->setOn(g.everywhere);
	everySwitch->setAccessibleName(lt("Laycue.Present.EveryScene"));
	connect(everySwitch, &QAbstractButton::toggled, this,
		[source](bool value) { setGraphicEverywhere(source, value); });
	every->addWidget(everySwitch);
	every->addWidget(innerLabel(card, lt("Laycue.Present.EveryScene"), 12, 500, color::textSecondary), 1);
	v->addLayout(every);
	cards_->addWidget(card);
}

} // namespace laycue::present

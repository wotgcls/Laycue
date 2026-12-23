#include "ui/clock-dock.hpp"

#include "packs/pack-link.hpp"
#include "packs/theme-bar.hpp"
#include "core/clock-core.hpp"
#include "render/clock-renderer.hpp"
#include "store/clock-io.hpp"
#include "ui/brand-mark.hpp"
#include "ui/controls.hpp"
#include "ui/pack-switcher.hpp"
#include "obs/scene-presence.hpp"
#include "ui/presence-text.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/style.hpp"
#include "ui/text.hpp"
#include "ui/tokens.hpp"
#include "ui/update-card.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QColorDialog>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScrollArea>
#include <QTime>
#include <QVBoxLayout>

#include <algorithm>
#include <cctype>
#include <functional>
#include <cstdio>
#include <vector>

namespace laycue::clock::ui {

using namespace laycue::ui;
using laycue::ui::page::innerLabel;

namespace {

constexpr int kPollMs = 200;
constexpr int kSaveMs = 700;
constexpr int kToastMs = 3000;

QString qs(const std::string &s)
{
	return QString::fromStdString(s);
}

std::string stdstr(const QString &s)
{
	return s.toStdString();
}

QColor qcolor(uint32_t rgb)
{
	return QColor(int((rgb >> 16) & 0xFF), int((rgb >> 8) & 0xFF), int(rgb & 0xFF));
}

} // namespace

// The big number: what the clock shows right now, in the colour of its level.
class Readout : public QWidget {
public:
	explicit Readout(QWidget *parent) : QWidget(parent)
	{
		setFixedHeight(92);
		setAccessibleName(lt("Laycue.Clock.Readout"));
	}

	void set(const QString &time, const QString &caption, int level)
	{
		time_ = time;
		caption_ = caption;
		level_ = level;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(Qt::NoPen);
		p.setBrush(color::recess);
		p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), size::radius + 2, size::radius + 2);
		QColor c = color::cream;
		if (level_ == 1)
			c = color::overlay;
		else if (level_ == 2)
			c = color::live;
		p.setPen(c);
		p.setFont(monoFont(44));
		p.drawText(QRectF(0, 6, width(), 56), Qt::AlignCenter, time_);
		p.setPen(color::textTertiary);
		p.setFont(uiFont(11, 600));
		p.drawText(QRectF(0, 62, width(), 24), Qt::AlignCenter, caption_);
	}

private:
	QString time_ = QStringLiteral("00:00");
	QString caption_;
	int level_ = 0;
};

ClockDock::ClockDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("LaycueClockDock");
	setAttribute(Qt::WA_StyledBackground, true);
	setMinimumWidth(280);
	loadBrandFonts();

	const PanelState saved = loadPanelState();
	settings_ = saved.settings;
	target_ = saved.targetSource;
	build();

	pollTimer_.setInterval(kPollMs);
	connect(&pollTimer_, &QTimer::timeout, this, &ClockDock::poll);
	saveTimer_.setSingleShot(true);
	saveTimer_.setInterval(kSaveMs);
	connect(&saveTimer_, &QTimer::timeout, this, &ClockDock::saveNow);
	toastTimer_.setSingleShot(true);
	toastTimer_.setInterval(kToastMs);
	connect(&toastTimer_, &QTimer::timeout, this, [this]() {
		if (toastLabel_)
			toastLabel_->hide();
	});
	poll();
	pollTimer_.start();
	packs::onPackApplied(this, "clock", [this](const packs::ThemePack &pack) {
		if (settings_.design != pack.clock.design) { // a new design comes with the place it was made for
			const DesignDefaults def = defaultsFor(Design(pack.clock.design));
			settings_.background = int(def.background);
			settings_.align = def.align;
			settings_.vertical = def.vertical;
		}
		settings_.design = pack.clock.design;
		settings_.text = pack.clock.text;
		settings_.accent = pack.clock.accent;
		settings_.panel = pack.clock.panel;
		rebuild();
		changed();
	});
	publishLook();
}

// Tells "Save my look" (Theme packs) how the timer looks now.
void ClockDock::publishLook()
{
	QJsonObject o;
	o["design"] = settings_.design;
	o["text"] = int(settings_.text);
	o["accent"] = int(settings_.accent);
	o["panel"] = int(settings_.panel);
	packs::publishLook("clock", QJsonDocument(o).toJson(QJsonDocument::Compact));
}

ClockDock::~ClockDock()
{
	pollTimer_.stop();
	saveNow();
}

void ClockDock::scheduleSave()
{
	saveTimer_.start();
}

void ClockDock::saveNow()
{
	PanelState state;
	state.settings = settings_;
	state.targetSource = target_;
	savePanelState(state);
}

void ClockDock::toast(const QString &text)
{
	if (!toastLabel_)
		return;
	toastLabel_->setText(text);
	toastLabel_->show();
	toastTimer_.start();
}

void ClockDock::runHotkey(int index)
{
	try {
		if (index == 0)
			startPause();
		else if (index == 1)
			reset();
	} catch (...) {
		obs_log(LOG_ERROR, "Laycue Clock: error running a hotkey");
	}
}

// ---- Building the panel ------------------------------------------------------------------------------------

void ClockDock::build()
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->setSpacing(0);
	auto *content = new QWidget(this);
	content->setObjectName("LaycueContent");
	content->setAttribute(Qt::WA_StyledBackground, true);
	content->setStyleSheet(panelStyleSheet());
	outer->addWidget(content);
	auto *contentLayout = new QVBoxLayout(content);
	contentLayout->setContentsMargins(0, 0, 0, 0);
	contentLayout->setSpacing(0);

	// If the panel is shorter than everything needs, it scrolls.
	contentLayout->addWidget(packHeader(content)); // stays on top while the page scrolls
	scroll_ = new QScrollArea(content);
	scroll_->setWidgetResizable(true);
	scroll_->setFrameShape(QFrame::NoFrame);
	scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	contentLayout->addWidget(scroll_);

	auto *footer = new QHBoxLayout(); // always in reach, like Show on screen in the other panels
	footer->setContentsMargins(size::margin, 4, size::margin, 8);
	showButton_ = new ActionButton(lt("Laycue.Clock.Show"), ActionButton::Kind::Primary, content);
	showButton_->setMinimumHeight(size::touch);
	connect(showButton_, &QAbstractButton::clicked, this, &ClockDock::toggleShown);
	footer->addWidget(showButton_);
	contentLayout->addLayout(footer);

	toastLabel_ = new QLabel(content);
	toastLabel_->setStyleSheet(
		QStringLiteral("background: %1; color: %2; border-radius: 16px; padding: 8px 14px; font-size: 12px;")
			.arg(hex(color::control), hex(color::cream)));
	toastLabel_->hide();
	contentLayout->addWidget(toastLabel_, 0, Qt::AlignHCenter);

	rebuild();
}

void ClockDock::rebuild()
{
	building_ = true;
	page_ = new QWidget();
	pageLayout_ = new QVBoxLayout(page_);
	pageLayout_->setContentsMargins(size::margin - size::shadowMargin, 6, size::margin - size::shadowMargin, 8);
	pageLayout_->setSpacing(6);

	// Header.
	auto *header = new QHBoxLayout();
	header->setContentsMargins(size::shadowMargin, 2, size::shadowMargin, 2);
	header->setSpacing(size::gapSmall);
	header->addWidget(innerLabel(page_, lt("Laycue.Clock.Heading"), 17, 700, color::cream));
	header->addStretch(1);
	statusLabel_ = innerLabel(page_, QString(), 12, 600, color::textSecondary);
	statusLabel_->setWordWrap(false);
	header->addWidget(statusLabel_);
	pageLayout_->addLayout(header);
	sceneLabel_ = innerLabel(page_, QString(), 12, 500, color::textTertiary);
	sceneLabel_->setWordWrap(true);
	sceneLabel_->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	pageLayout_->addWidget(sceneLabel_);

	const bool haveLayer = status_.found;
	auto *stage = new Surface(2, page_);
	auto *v = new QVBoxLayout(stage);
	v->setSpacing(size::gapSmall);
	stage->setPadding(12, 8, 12, 10);

	readout_ = new Readout(stage);
	v->addWidget(readout_);

	if (!haveLayer)
		v->addWidget(innerLabel(stage, lt("Laycue.Clock.NoLayer"), 12, 400, color::textSecondary));
	{
		auto *row = new QHBoxLayout();
		row->setSpacing(size::gapSmall);
		startButton_ = new ActionButton(lt("Laycue.Clock.Start"), ActionButton::Kind::Secondary, stage);
		startButton_->setMinimumHeight(size::controlHeight + 6);
		connect(startButton_, &QAbstractButton::clicked, this, &ClockDock::startPause);
		row->addWidget(startButton_, 3);
		auto *resetButton = new ActionButton(lt("Laycue.Clock.Reset"), ActionButton::Kind::Secondary, stage);
		resetButton->setMinimumHeight(size::controlHeight + 6);
		connect(resetButton, &QAbstractButton::clicked, this, &ClockDock::reset);
		row->addWidget(resetButton, 2);
		v->addLayout(row);

		auto *nudge = new QHBoxLayout();
		nudge->setSpacing(size::gapSmall);
		const auto addNudge = [&](const QString &text, int seconds) {
			auto *b = new ActionButton(text, ActionButton::Kind::Secondary, stage);
			connect(b, &QAbstractButton::clicked, this,
				[this, seconds]() { adjustClock(target_, seconds); });
			nudge->addWidget(b, 1);
		};
		addNudge(lt("Laycue.Clock.Minus1"), -60);
		addNudge(lt("Laycue.Clock.Plus1"), 60);
		v->addLayout(nudge);
	}

	// What it counts. "At a time" comes first: it is what a service needs ("count down to 5:00 PM").
	static const int kModeOrder[3] = {int(Mode::Until), int(Mode::Countdown), int(Mode::CountUp)};
	auto *mode = new Segmented(stage);
	mode->setItems({lt("Laycue.Clock.Mode.2"), lt("Laycue.Clock.Mode.0"), lt("Laycue.Clock.Mode.1")});
	int modeIndex = 0;
	for (int i = 0; i < 3; ++i) {
		if (kModeOrder[i] == settings_.mode)
			modeIndex = i;
	}
	mode->setCurrent(modeIndex);
	mode->setAccessibleName(lt("Laycue.Clock.Mode"));
	connect(mode, &Segmented::changed, this, [this](int i) {
		settings_.mode = kModeOrder[std::clamp(i, 0, 2)];
		rebuild();
		changed();
	});
	v->addWidget(mode);

	entryHint_ = innerLabel(stage, QString(), 11, 500, color::overlay);
	entryHint_->hide();
	nowLabel_ = nullptr;
	if (settings_.mode == int(Mode::Until)) {
		// Count down to a time of day, read from this computer's clock, so nobody has to work out the minutes.
		int targetSecond = 0;
		if (!parseTimeOfDay(settings_.target, targetSecond))
			targetSecond = 10 * 3600;
		auto *entry = new QWidget(stage);
		auto *h = new QHBoxLayout(entry);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(size::gapSmall);
		auto *name = innerLabel(entry, lt("Laycue.Clock.StartsAt"), 11, 600, color::textTertiary);
		name->setFixedWidth(64);
		name->setWordWrap(true);
		h->addWidget(name, 0, Qt::AlignVCenter);
		auto nudge = [&](const QString &text, int delta) {
			auto *b = new ActionButton(text, ActionButton::Kind::Secondary, entry);
			connect(b, &QAbstractButton::clicked, this, [this, delta]() {
				int t = 0;
				if (!parseTimeOfDay(settings_.target, t))
					t = 10 * 3600;
				settings_.target = formatTimeOfDay24(shiftTimeOfDay(t, delta));
				rebuild();
				changed();
			});
			return b;
		};
		h->addWidget(nudge(lt("Laycue.Clock.Minus5"), -300));
		auto *edit = new QLineEdit(entry);
		edit->setText(qs(formatTimeOfDay(targetSecond)));
		edit->setAlignment(Qt::AlignCenter);
		edit->setPlaceholderText("5:00 PM");
		connect(edit, &QLineEdit::textEdited, this, [this](const QString &text) {
			int secondOfDay = 0;
			std::string lowered = stdstr(text.trimmed());
			std::transform(lowered.begin(), lowered.end(), lowered.begin(),
				       [](unsigned char c) { return char(std::tolower(c)); });
			const bool ok = parseTimeOfDay(lowered, secondOfDay);
			entryHint_->setVisible(!ok && !text.trimmed().isEmpty());
			entryHint_->setText(lt("Laycue.Clock.TargetHint"));
			if (!ok)
				return; // wait until it reads as a time
			settings_.target = formatTimeOfDay24(secondOfDay);
			changed();
		});
		h->addWidget(edit, 1);
		h->addWidget(nudge(lt("Laycue.Clock.Plus5"), 300));
		v->addWidget(entry);
		v->addWidget(entryHint_);

		nowLabel_ = innerLabel(stage, QString(), 12, 600, color::cream);
		nowLabel_->setWordWrap(true);
		v->addWidget(nowLabel_);

		// Quick starts, worked out from this computer's clock right now.
		auto *quick = new QHBoxLayout();
		quick->setSpacing(size::gapSmall);
		auto quickButton = [&](const QString &text, std::function<int(int)> from) {
			auto *b = new ActionButton(text, ActionButton::Kind::Secondary, stage);
			connect(b, &QAbstractButton::clicked, this, [this, from]() {
				const QTime now = QTime::currentTime();
				const int nowSecond = now.hour() * 3600 + now.minute() * 60;
				settings_.target = formatTimeOfDay24(from(nowSecond));
				rebuild();
				changed();
			});
			quick->addWidget(b, 1);
		};
		quickButton(lt("Laycue.Clock.In15"), [](int now) { return shiftTimeOfDay(now, 15 * 60); });
		quickButton(lt("Laycue.Clock.In30"), [](int now) { return shiftTimeOfDay(now, 30 * 60); });
		quickButton(lt("Laycue.Clock.NextHour"),
			    [](int now) { return shiftTimeOfDay(now - now % 3600, 3600); });
		v->addLayout(quick);
	} else if (settings_.mode == int(Mode::Countdown)) {
		auto *entry = new QWidget(stage);
		auto *h = new QHBoxLayout(entry);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(size::gapSmall);
		auto *name = innerLabel(entry, lt("Laycue.Clock.Duration"), 11, 600, color::textTertiary);
		name->setFixedWidth(64);
		name->setWordWrap(true);
		h->addWidget(name, 0, Qt::AlignVCenter);
		auto *edit = new QLineEdit(entry);
		edit->setText(qs(settings_.duration));
		edit->setPlaceholderText("05:00");
		connect(edit, &QLineEdit::textEdited, this, [this](const QString &text) {
			double seconds = 0.0;
			const bool ok = parseDuration(stdstr(text), seconds);
			entryHint_->setVisible(!ok && !text.trimmed().isEmpty());
			entryHint_->setText(lt("Laycue.Clock.DurationHint"));
			if (!ok)
				return;
			settings_.duration = stdstr(text.trimmed());
			changed();
		});
		h->addWidget(edit, 1);
		v->addWidget(entry);
		v->addWidget(entryHint_);
		auto *presets = new QHBoxLayout();
		presets->setSpacing(size::gapSmall);
		for (int minutes : {5, 10, 15, 30}) {
			auto *b = new ActionButton(lt("Laycue.Clock.PresetMinutes").arg(minutes),
						   ActionButton::Kind::Secondary, stage);
			connect(b, &QAbstractButton::clicked, this, [this, minutes]() {
				char text[16];
				snprintf(text, sizeof(text), "%02d:00", minutes);
				settings_.duration = text;
				rebuild();
				changed();
			});
			presets->addWidget(b, 1);
		}
		v->addLayout(presets);
	}

	auto *labelRow = new QWidget(stage);
	auto *lh = new QHBoxLayout(labelRow);
	lh->setContentsMargins(0, 0, 0, 0);
	lh->setSpacing(size::gapSmall);
	auto *lname = innerLabel(labelRow, lt("Laycue.Clock.Label"), 11, 600, color::textTertiary);
	lname->setFixedWidth(64);
	lname->setWordWrap(true);
	lh->addWidget(lname, 0, Qt::AlignVCenter);
	auto *labelEdit = new QLineEdit(labelRow);
	labelEdit->setText(qs(settings_.label));
	labelEdit->setPlaceholderText(lt("Laycue.Clock.LabelPlaceholder"));
	connect(labelEdit, &QLineEdit::textEdited, this, [this](const QString &text) {
		settings_.label = stdstr(text);
		changed();
	});
	lh->addWidget(labelEdit, 1);
	v->addWidget(labelRow);

	if (Mode(settings_.mode) != Mode::CountUp && settings_.atEnd == int(AtEnd::Message)) {
		auto *endRow = new QWidget(stage);
		auto *eh = new QHBoxLayout(endRow);
		eh->setContentsMargins(0, 0, 0, 0);
		eh->setSpacing(size::gapSmall);
		auto *endName = innerLabel(endRow, lt("Laycue.Clock.EndText"), 11, 600, color::textTertiary);
		endName->setFixedWidth(64);
		endName->setWordWrap(true);
		eh->addWidget(endName, 0, Qt::AlignVCenter);
		auto *endEdit = new QLineEdit(endRow);
		endEdit->setText(qs(settings_.endText));
		endEdit->setPlaceholderText(QStringLiteral("00:00"));
		connect(endEdit, &QLineEdit::textEdited, this, [this](const QString &text) {
			settings_.endText = stdstr(text);
			changed();
		});
		eh->addWidget(endEdit, 1);
		v->addWidget(endRow);
	}

	// Options fold away into one row.
	optionsRow_ = new RowButton(stage);
	optionsRow_->setTitle(lt("Laycue.Clock.Options"));
	connect(optionsRow_, &RowButton::clicked, this, [this]() {
		optionsOpen_ = !optionsOpen_;
		refreshOptions();
	});
	v->addWidget(optionsRow_);

	optionsBox_ = new QWidget(stage);
	auto *ov = new QVBoxLayout(optionsBox_);
	ov->setContentsMargins(0, 0, 0, 0);
	ov->setSpacing(size::gapSmall);

	auto *design = new RowButton(optionsBox_);
	design->setTitle(lt("Laycue.Clock.Design"));
	design->setValue(lt(designKey(Design(settings_.design))));
	design->setOpen(true);
	connect(design, &RowButton::clicked, this, &ClockDock::pickDesign);
	ov->addWidget(design);
	ov->addWidget(new packs::ThemeBar("clock", optionsBox_));

	ov->addWidget(innerLabel(optionsBox_, lt("Laycue.Clock.Background"), 11, 600, color::textTertiary));
	auto *bg = new Segmented(optionsBox_);
	bg->setItems(
		{lt("Laycue.Clock.Background.0"), lt("Laycue.Clock.Background.1"), lt("Laycue.Clock.Background.2")});
	bg->setCurrent(settings_.background);
	bg->setAccessibleName(lt("Laycue.Clock.Background"));
	connect(bg, &Segmented::changed, this, [this](int i) {
		settings_.background = i;
		changed();
	});
	ov->addWidget(bg);

	ov->addWidget(innerLabel(optionsBox_, lt("Laycue.Clock.Position"), 11, 600, color::textTertiary));
	auto *align = new Segmented(optionsBox_);
	align->setItems({lt("Laycue.Clock.Left"), lt("Laycue.Clock.Centre"), lt("Laycue.Clock.Right")});
	align->setCurrent(settings_.align);
	connect(align, &Segmented::changed, this, [this](int i) {
		settings_.align = i;
		changed();
	});
	ov->addWidget(align);
	auto *vertical = new Segmented(optionsBox_);
	vertical->setItems({lt("Laycue.Clock.Top"), lt("Laycue.Clock.Middle"), lt("Laycue.Clock.Bottom")});
	vertical->setCurrent(settings_.vertical);
	connect(vertical, &Segmented::changed, this, [this](int i) {
		settings_.vertical = i;
		changed();
	});
	ov->addWidget(vertical);

	const auto stepper = [&](const QString &title, const QString &value, auto minus, auto plus) {
		auto *r = new QHBoxLayout();
		r->setSpacing(size::gapSmall);
		r->addWidget(innerLabel(optionsBox_, title, 13, 600, color::cream), 1);
		auto *m = new ActionButton(QStringLiteral("−"), ActionButton::Kind::Secondary, optionsBox_);
		connect(m, &QAbstractButton::clicked, this, minus);
		r->addWidget(m);
		auto *val = innerLabel(optionsBox_, value, 13, 600, color::cream);
		val->setAlignment(Qt::AlignCenter);
		val->setWordWrap(false);
		val->setMinimumWidth(60);
		r->addWidget(val);
		auto *pl = new ActionButton(QStringLiteral("+"), ActionButton::Kind::Secondary, optionsBox_);
		connect(pl, &QAbstractButton::clicked, this, plus);
		r->addWidget(pl);
		ov->addLayout(r);
	};
	stepper(
		lt("Laycue.Clock.Size"), QStringLiteral("%1%").arg(settings_.sizePercent),
		[this]() {
			settings_.sizePercent -= 10;
			rebuild();
			changed();
		},
		[this]() {
			settings_.sizePercent += 10;
			rebuild();
			changed();
		});
	stepper(
		lt("Laycue.Clock.WarnSeconds"), lt("Laycue.Clock.Seconds").arg(settings_.warnSeconds),
		[this]() {
			settings_.warnSeconds -= 15;
			rebuild();
			changed();
		},
		[this]() {
			settings_.warnSeconds += 15;
			rebuild();
			changed();
		});

	ov->addWidget(innerLabel(optionsBox_, lt("Laycue.Clock.AtEnd"), 11, 600, color::textTertiary));
	auto *atEnd = new Segmented(optionsBox_);
	atEnd->setItems({lt("Laycue.Clock.AtEnd.0"), lt("Laycue.Clock.AtEnd.1"), lt("Laycue.Clock.AtEnd.2")});
	atEnd->setAccessibleName(lt("Laycue.Clock.AtEnd"));
	atEnd->setCurrent(settings_.atEnd);
	connect(atEnd, &Segmented::changed, this, [this](int i) {
		settings_.atEnd = i;
		rebuild(); // the words are only asked for when they are used
		changed();
	});
	ov->addWidget(atEnd);

	ov->addWidget(innerLabel(optionsBox_, lt("Laycue.Clock.Colours"), 11, 600, color::textTertiary));
	auto *colours = new QHBoxLayout();
	colours->setSpacing(size::gapSmall);
	const auto addColour = [&](const QString &title, uint32_t ClockSettings::*which) {
		auto *b = new ActionButton(title, ActionButton::Kind::Secondary, optionsBox_);
		connect(b, &QAbstractButton::clicked, this, [this, which, title]() { pickColour(which, title); });
		colours->addWidget(b, 1);
	};
	addColour(lt("Laycue.Clock.TextColour"), &ClockSettings::text);
	addColour(lt("Laycue.Clock.AccentColour"), &ClockSettings::accent);
	addColour(lt("Laycue.Clock.PanelColour"), &ClockSettings::panel);
	ov->addLayout(colours);
	stepper(
		lt("Laycue.Clock.PanelOpacity"), QStringLiteral("%1%").arg(settings_.panelOpacity),
		[this]() {
			settings_.panelOpacity -= 10;
			rebuild();
			changed();
		},
		[this]() {
			settings_.panelOpacity += 10;
			rebuild();
			changed();
		});
	v->addWidget(optionsBox_);
	pageLayout_->addWidget(stage);

	// What is only needed now and then: which layer this is, and updates.
	auto *moreRow = new RowButton(page_);
	moreRow->setTitle(lt("Laycue.Packs.MoreOptions"));
	pageLayout_->addWidget(moreRow);
	auto *more = new QWidget(page_);
	auto *mv = new QVBoxLayout(more);
	mv->setContentsMargins(0, 0, 0, 0);
	mv->setSpacing(6);
	// The layer: which clock source this panel controls.
	mv->addWidget(innerLabel(more, lt("Laycue.Clock.Layer").toUpper(), 11, 700, color::textTertiary));
	auto *layer = new Surface(1, more);
	auto *lv = new QVBoxLayout(layer);
	lv->setSpacing(size::gapSmall);
	layer->setPadding(14, 10, 14, 10);
	lv->addWidget(
		innerLabel(layer, haveLayer ? qs(target_) : lt("Laycue.Clock.NoLayerShort"), 13, 600, color::cream));
	lv->addWidget(innerLabel(layer, lt("Laycue.Clock.LayerHelp"), 11, 400, color::textTertiary));
	auto *lrow = new QHBoxLayout();
	lrow->setSpacing(size::gapSmall);
	auto *here = new ActionButton(lt("Laycue.Clock.AddToScene"), ActionButton::Kind::Secondary, layer);
	connect(here, &QAbstractButton::clicked, this, [this]() { addLayer(false); });
	lrow->addWidget(here, 1);
	auto *all = new ActionButton(lt("Laycue.Clock.AddToAll"), ActionButton::Kind::Secondary, layer);
	connect(all, &QAbstractButton::clicked, this, [this]() { addLayer(true); });
	lrow->addWidget(all, 1);
	lv->addLayout(lrow);
	mv->addWidget(layer);

	mv->addWidget(innerLabel(more, lt("Laycue.Update.Heading").toUpper(), 11, 700, color::textTertiary));
	mv->addWidget(new UpdateCard(updater_, more));
	more->setVisible(moreOpen_);
	moreRow->setOpen(moreOpen_);
	connect(moreRow, &RowButton::clicked, this, [this, more, moreRow]() {
		moreOpen_ = !moreOpen_;
		more->setVisible(moreOpen_);
		moreRow->setOpen(moreOpen_);
	});
	pageLayout_->addWidget(more);
	pageLayout_->addStretch(1);

	QWidget *old = scroll_->takeWidget();
	scroll_->setWidget(page_);
	if (old)
		old->deleteLater();
	refreshOptions();
	building_ = false;
	poll();
}

void ClockDock::refreshOptions()
{
	if (!optionsRow_)
		return;
	static const char *const modes[] = {"Laycue.Clock.Mode.0", "Laycue.Clock.Mode.1", "Laycue.Clock.Mode.2"};
	optionsRow_->setValue(lt(designKey(Design(settings_.design))) + QStringLiteral(" · ") +
			      lt(modes[std::clamp(settings_.mode, 0, 2)]));
	optionsRow_->setOpen(optionsOpen_);
	optionsBox_->setVisible(optionsOpen_);
}

// ---- Acting on the clock -------------------------------------------------------------------------------------

void ClockDock::applyNow()
{
	if (!target_.empty())
		applyToSource(target_, settings_);
}

void ClockDock::changed()
{
	if (building_)
		return;
	sanitize(settings_);
	publishLook();
	applyNow();
	scheduleSave();
}

void ClockDock::startPause()
{
	if (!status_.found) {
		addLayer(false); // the first time, Laycue puts the timer in the scene itself
		poll();
		if (!status_.found)
			return; // it said why
		if (status_.running)
			return; // counting to a time of day runs from the moment it exists
	}
	toggleClock(target_);
	poll();
}

void ClockDock::toggleShown()
{
	if (shown_)
		hideInLiveScene(target_);
	else if (!status_.found)
		addLayer(false); // the first time, Laycue puts the timer in the scene itself
	else
		bringToLiveScene(target_);
	poll();
}

void ClockDock::reset()
{
	if (!status_.found)
		return;
	resetClock(target_);
	poll();
}

void ClockDock::addLayer(bool everywhere)
{
	std::string error;
	const std::string name = addToCurrentScene(target_, error);
	if (name.empty()) {
		toast(qs(error));
		return;
	}
	target_ = name;
	applyNow();
	bringToLiveScene(name);
	if (everywhere) {
		const int added = addToAllScenes(name);
		toast(lt("Laycue.Clock.AddedToScenes").arg(added));
	} else {
		toast(lt("Laycue.Clock.AddedToScene"));
	}
	scheduleSave();
	poll();
}

void ClockDock::pickDesign()
{
	QMenu menu(this);
	for (int i = 0; i < kDesignCount; ++i) {
		QAction *a = menu.addAction(lt(designKey(Design(i))));
		a->setCheckable(true);
		a->setChecked(i == settings_.design);
		a->setData(i);
	}
	QAction *chosen = menu.exec(QCursor::pos());
	if (!chosen)
		return;
	settings_.design = chosen->data().toInt();
	// A design starts with the look it was made for; the operator can change it after.
	const DesignDefaults def = defaultsFor(Design(settings_.design));
	settings_.background = int(def.background);
	settings_.align = def.align;
	settings_.vertical = def.vertical;
	optionsOpen_ = true;
	rebuild();
	changed();
}

void ClockDock::pickColour(uint32_t ClockSettings::*which, const QString &title)
{
	const QColor chosen = QColorDialog::getColor(qcolor(settings_.*which), this, title);
	if (!chosen.isValid())
		return;
	settings_.*which = (uint32_t(chosen.red()) << 16) | (uint32_t(chosen.green()) << 8) | uint32_t(chosen.blue());
	changed();
}

void ClockDock::poll()
{
	try {
		const bool hadLayer = status_.found;
		if (target_.empty()) { // the first clock layer found takes over
			const std::vector<std::string> sources = listClockSources();
			if (!sources.empty())
				target_ = sources.front();
		}
		status_ = statusOf(target_);
		if (!status_.found) { // the remembered clock is gone (another scene collection): use one that exists
			const std::vector<std::string> sources = listClockSources();
			if (!sources.empty() && sources.front() != target_) {
				target_ = sources.front();
				status_ = statusOf(target_);
			}
		}
		if (status_.found)
			stepAside(target_);
		if (status_.found != hadLayer && !building_) {
			rebuild(); // show the controls (or the empty state) that fit
			return;
		}
		if (sceneLabel_) {
			bool live = false;
			sceneLabel_->setText(status_.found ? presenceText(presenceOf(target_), live) : QString());
			shown_ = live;
			showButton_->setText(live ? lt("Laycue.Clock.Hide") : lt("Laycue.Clock.Show"));
			sceneLabel_->setVisible(!sceneLabel_->text().isEmpty());
			sceneLabel_->setStyleSheet(
				labelStyle(live ? color::next : color::textTertiary, sceneLabel_->font()));
		}
		if (nowLabel_) {
			const QTime now = QTime::currentTime();
			const int nowSecond = now.hour() * 3600 + now.minute() * 60 + now.second();
			int targetSecond = 0;
			if (parseTimeOfDay(settings_.target, targetSecond)) {
				const double wait = secondsUntilTimeOfDay(nowSecond, targetSecond);
				QString text = lt("Laycue.Clock.NowLine")
						       .arg(qs(formatTimeOfDay(nowSecond)), qs(describeWait(wait)));
				if (targetSecond < nowSecond)
					text += lt("Laycue.Clock.Tomorrow");
				nowLabel_->setText(text);
			}
		}
		if (!readout_)
			return;
		if (!status_.found) {
			readout_->set(QStringLiteral("--:--"), lt("Laycue.Clock.NoLayerShort"), 0);
			statusLabel_->setText(QString());
			return;
		}
		std::string text = formatTime(status_.seconds, status_.countdown && !status_.overtime);
		if (status_.overtime)
			text = "+" + text;
		QString caption = status_.running ? lt("Laycue.Clock.Running") : lt("Laycue.Clock.Stopped");
		if (status_.finished && !status_.overtime)
			caption = settings_.atEnd == int(AtEnd::Message) && !settings_.endText.empty()
					  ? qs(settings_.endText)
					  : lt("Laycue.Clock.Finished");
		readout_->set(qs(text), caption, status_.level);
		statusLabel_->setText(caption);
		const bool done = status_.finished && !status_.overtime && settings_.mode == int(Mode::Countdown);
		if (startButton_)
			startButton_->setText(status_.running && !done ? lt("Laycue.Clock.Pause")
								       : lt("Laycue.Clock.Start"));
	} catch (...) {
		obs_log(LOG_ERROR, "Laycue Clock: error updating the panel");
	}
}

} // namespace laycue::clock::ui

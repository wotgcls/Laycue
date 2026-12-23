#include "ui/pages/new-layout-page.hpp"

#include "core/layouts.hpp"
#include "features/app.hpp"
#include "features/layout-backdrop.hpp"
#include "obs/layout-scene.hpp"
#include "obs/overlay-items.hpp"
#include "obs/pixel-reader.hpp"
#include "obs/scene-reader.hpp"
#include "obs/scene-util.hpp"
#include "packs/pack-link.hpp"
#include "slides/slide-control.hpp"
#include "slides/slide-source.hpp"
#include "slides/soft-backdrop.hpp"
#include "ui/controls.hpp"
#include "ui/labels.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/template-card.hpp"
#include "ui/tokens.hpp"

#include <QAbstractButton>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

#include <obs-module.h>
#include <obs.hpp>

#include <algorithm>

namespace laycue::ui {

namespace {
// Stands for the Laycue Slides layer when there is none yet: it is made together with the layout.
constexpr const char *kNewSlides = "new:laycue_slides";
// Stands for the verses and songs of this layout.
constexpr const char *kWords = "new:laycue_words";
// The background choices, in the order they are shown.
constexpr int kNone = 0;
constexpr int kBible = 1;
constexpr int kPicture = 2;
} // namespace

using namespace page;

namespace {

bool isSlides(const std::string &uuid)
{
	if (uuid == kNewSlides)
		return true;
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.c_str());
	return source && str(obs_source_get_unversioned_id(source)) == "laycue_slides";
}

} // namespace

namespace {

// Pictures Laycue made for a layout, and the layers "Verses and songs" stands for.
bool isLaycuesOwn(const std::string &uuid, const std::string &name)
{
	for (const char *prefix : {"Laycue · ", "Laycue words · ", "Laycue background · ", "Laycue frames · "}) {
		if (name.rfind(prefix, 0) == 0)
			return true;
	}
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.c_str());
	const std::string id = str(source ? obs_source_get_unversioned_id(source) : nullptr);
	return id == "laycue_scripture" || id == "laycue_lyrics" || id == slides::kWordsId;
}

} // namespace

NewLayoutPage::NewLayoutPage(App &app, int initialTemplate, const Layout *existing, QWidget *parent)
	: PageFrame(lt("Laycue.Layouts.Title"), lt(existing ? "Laycue.Layout.EditTitle" : "Laycue.Layout.NewTitle"),
		    parent),
	  app_(app)
{
	if (existing) {
		editing_ = true;
		existing_ = *existing;
		const auto &all = layoutTemplates();
		for (size_t i = 0; i < all.size(); ++i) {
			if (existing->templateId == all[i].id)
				initialTemplate = int(i);
		}
	}
	const bool shapeChosen = initialTemplate >= 0 && initialTemplate < int(layoutTemplates().size());
	if (shapeChosen)
		template_ = initialTemplate;
	// Everything a slot can show: sources with a picture, and the operator's own scenes.
	for (const VideoSourceInfo &source : listVideoSources()) {
		if (isLaycuesOwn(source.uuid, source.name))
			continue; // Laycue's own pictures aren't something to put in a layout
		available_.push_back({source.uuid, source.name, QString()});
	}
	for (const OverlayItem &item : readAllItems()) {
		for (Choice &c : available_) {
			if (c.uuid == item.sourceUuid && c.kind.isEmpty())
				c.kind = kindDisplayName(item.kind);
		}
	}
	for (const SceneInfo &scene : readSnapshot().scenes) {
		if (scene.name.rfind("Laycue · ", 0) == 0)
			continue;
		available_.push_back({scene.uuid, scene.name, lt("Laycue.Kind.Scene")});
	}

	if (obs_source_get_display_name(slides::kWordsId))
		available_.insert(available_.begin(), {kWords, lt("Laycue.Layout.Words").toStdString(), QString()});
	const bool haveSlides =
		std::any_of(available_.begin(), available_.end(), [](const Choice &c) { return isSlides(c.uuid); });
	if (!haveSlides && obs_source_get_display_name("laycue_slides"))
		available_.push_back({kNewSlides, "Laycue Slides", QString()});

	// 1. The shape. Opened from a shape on the Layouts tab, it is already chosen: one line says which, with a way to change it.
	if (!shapeChosen) {
		body()->addWidget(label(this, lt("Laycue.Layout.Intro"), 12, 400, color::textSecondary));
		body()->addWidget(label(this, lt("Laycue.Layout.StepShape"), 13, 700, color::cream));
	}
	auto *shapes = new QWidget(this);
	auto *grid = new QGridLayout(shapes);
	grid->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	grid->setHorizontalSpacing(size::gapSmall);
	grid->setVerticalSpacing(size::gapSmall);
	const auto &all = layoutTemplates();
	for (size_t i = 0; i < all.size(); ++i) {
		auto *card = new TemplateCard(all[i], shapes);
		connect(card, &QAbstractButton::clicked, this, [this, i]() { selectTemplate(int(i)); });
		cards_.push_back(card);
		grid->addWidget(card, int(i / 3), int(i % 3));
	}
	for (int column = 0; column < 3; ++column)
		grid->setColumnStretch(column, 1);
	if (shapeChosen) {
		auto *line = new QWidget(this);
		auto *lineLayout = new QHBoxLayout(line);
		lineLayout->setContentsMargins(0, 0, 0, 0);
		lineLayout->setSpacing(size::gapSmall);
		shapeLabel_ = label(line, QString(), 13, 700, color::cream);
		lineLayout->addWidget(shapeLabel_, 1);
		auto *change = button(line, lt("Laycue.Layout.ChangeShape"), "laycueLink");
		connect(change, &QAbstractButton::clicked, this,
			[shapes]() { shapes->setVisible(!shapes->isVisible()); });
		lineLayout->addWidget(change);
		body()->addWidget(line);
		shapes->hide();
	}
	body()->addWidget(shapes);

	// 2. What goes where.
	body()->addWidget(label(this, lt(shapeChosen ? "Laycue.Layout.StepSourcesFirst" : "Laycue.Layout.StepSources"),
				13, 700, color::cream));
	slotsHost_ = new QWidget(this);
	auto *slotsLayout = new QVBoxLayout(slotsHost_);
	slotsLayout->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	slotsLayout->setSpacing(size::gapSmall);
	body()->addWidget(slotsHost_);

	// For a two-part split: how much room the first part gets.
	splitBox_ = new QWidget(this);
	auto *splitLayout = new QHBoxLayout(splitBox_);
	splitLayout->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	splitLayout->setSpacing(size::gapSmall);
	splitLayout->addWidget(innerLabel(splitBox_, lt("Laycue.Layout.Split"), 13, 600, color::cream), 1);
	auto *less = button(splitBox_, QStringLiteral("\u2212"), "laycueSecondary");
	less->setAccessibleName(lt("Laycue.Layout.SplitLess"));
	connect(less, &QAbstractButton::clicked, this, [this]() {
		split_ = std::max(kMinSplit, split_ - kSplitStep);
		showSplit();
		showFollow();
	});
	splitLayout->addWidget(less);
	splitValue_ = innerLabel(splitBox_, QString(), 13, 700, color::cream);
	splitValue_->setAlignment(Qt::AlignCenter);
	splitValue_->setMinimumWidth(80);
	splitLayout->addWidget(splitValue_);
	auto *more = button(splitBox_, QStringLiteral("+"), "laycueSecondary");
	more->setAccessibleName(lt("Laycue.Layout.SplitMore"));
	connect(more, &QAbstractButton::clicked, this, [this]() {
		split_ = std::min(kMaxSplit, split_ + kSplitStep);
		showSplit();
		showFollow();
	});
	splitLayout->addWidget(more);
	body()->addWidget(splitBox_);

	// Follow the speaker, in a part too narrow for the whole camera picture.
	followBox_ = new QWidget(this);
	auto *followLayout = new QVBoxLayout(followBox_);
	followLayout->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	followLayout->setSpacing(size::gapSmall);
	followLayout->addWidget(innerLabel(followBox_, lt("Laycue.Layout.Follow"), 13, 600, color::cream));
	followSeg_ = new Segmented(followBox_);
	followSeg_->setAccessibleName(lt("Laycue.Layout.Follow"));
	connect(followSeg_, &Segmented::changed, this, [this](int index) {
		follow_ = index > 0 && index <= int(followParts_.size()) ? followParts_[size_t(index) - 1] : -1;
		showWords();
	});
	followLayout->addWidget(followSeg_);
	followLayout->addWidget(innerLabel(followBox_, lt("Laycue.Layout.FollowHint"), 11, 400, color::textTertiary));
	body()->addWidget(followBox_);

	// Verses and songs: over the picture, or in one of the parts.
	wordsBox_ = new QWidget(this);
	auto *wordsLayout = new QVBoxLayout(wordsBox_);
	wordsLayout->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	wordsLayout->setSpacing(size::gapSmall);
	wordsLayout->addWidget(innerLabel(wordsBox_, lt("Laycue.Layout.WordsWhere"), 13, 600, color::cream));
	wordsSeg_ = new Segmented(wordsBox_);
	wordsSeg_->setAccessibleName(lt("Laycue.Layout.WordsWhere"));
	connect(wordsSeg_, &Segmented::changed, this, [this](int index) {
		words_ = index - 1;
		wordsPicked_ = true;
	});
	wordsLayout->addWidget(wordsSeg_);
	wordsLayout->addWidget(innerLabel(wordsBox_, lt("Laycue.Layout.WordsHint"), 11, 400, color::textTertiary));
	body()->addWidget(wordsBox_);

	// 3. How it fits and what it's called.
	auto *card = new Surface(1, this);
	auto *c = new QVBoxLayout(card);
	c->setSpacing(size::gapSmall + 2);
	card->setPadding(12, 12, 12, 12);
	c->addWidget(innerLabel(card, lt("Laycue.Layout.Fit"), 12, 600, color::textSecondary));
	fitSeg_ = new Segmented(card);
	fitSeg_->setItems({lt("Laycue.Layout.FitFill"), lt("Laycue.Layout.FitWhole")});
	fitSeg_->setCurrent(1); // show everything: nothing gets cropped unless the operator asks for it
	c->addWidget(fitSeg_);
	c->addWidget(innerLabel(card, lt("Laycue.Layout.FitHint"), 11, 400, color::textTertiary));
	c->addWidget(innerLabel(card, lt("Laycue.Layout.Background"), 12, 600, color::textSecondary));
	backgroundSeg_ = new Segmented(card);
	backgroundSeg_->setItems({lt("Laycue.Layout.BackgroundNone"), lt("Laycue.Layout.BackgroundBible"),
				  lt("Laycue.Layout.BackgroundPicture")});
	backgroundSeg_->setAccessibleName(lt("Laycue.Layout.Background"));
	connect(backgroundSeg_, &Segmented::changed, this, [this](int) { showBackground(); });
	c->addWidget(backgroundSeg_);
	backgroundRow_ = new QWidget(card);
	auto *backgroundLayout = new QHBoxLayout(backgroundRow_);
	backgroundLayout->setContentsMargins(0, 0, 0, 0);
	backgroundLayout->setSpacing(size::gapSmall);
	auto *choose = button(backgroundRow_, lt("Laycue.Layout.BackgroundChoose"), "laycueSecondary");
	connect(choose, &QAbstractButton::clicked, this, &NewLayoutPage::chooseBackground);
	backgroundLayout->addWidget(choose);
	backgroundLayout->addStretch(1);
	backgroundLayout->addWidget(
		innerLabel(backgroundRow_, lt("Laycue.Layout.BackgroundBlur"), 12, 500, color::textSecondary));
	blurSwitch_ = new Switch(backgroundRow_);
	blurSwitch_->setAccessibleName(lt("Laycue.Layout.BackgroundBlur"));
	connect(blurSwitch_, &QAbstractButton::toggled, this, [this](bool) { showBackground(); });
	backgroundLayout->addWidget(blurSwitch_);
	c->addWidget(backgroundRow_);
	backgroundPicture_ = new QLabel(card);
	backgroundPicture_->setFixedSize(160, 90);
	c->addWidget(backgroundPicture_);
	movingSeg_ = new Segmented(card);
	movingSeg_->setItems({lt("Laycue.Layout.Still"), lt("Laycue.Layout.Animated")});
	movingSeg_->setAccessibleName(lt("Laycue.Layout.Background"));
	c->addWidget(movingSeg_);
	clearRow_ = new QWidget(card);
	auto *clearLayout = new QHBoxLayout(clearRow_);
	clearLayout->setContentsMargins(0, 0, 0, 0);
	clearLayout->setSpacing(size::gapSmall);
	clearLayout->addWidget(innerLabel(clearRow_, lt("Laycue.Layout.KeepClear"), 12, 600, color::textSecondary), 1);
	clearSwitch_ = new Switch(clearRow_);
	clearSwitch_->setAccessibleName(lt("Laycue.Layout.KeepClear"));
	clearSwitch_->setOn(true);
	clearLayout->addWidget(clearSwitch_);
	c->addWidget(clearRow_);
	backgroundLabel_ = innerLabel(card, QString(), 11, 400, color::textTertiary);
	backgroundLabel_->setWordWrap(true);
	c->addWidget(backgroundLabel_);
	showBackground();
	c->addWidget(innerLabel(card, lt("Laycue.Add.Name"), 12, 600, color::textSecondary));
	nameEdit_ = new QLineEdit(card);
	nameEdit_->setAccessibleName(lt("Laycue.Add.Name"));
	connect(nameEdit_, &QLineEdit::textChanged, this, [this]() {
		if (!settingName_)
			nameEdited_ = true;
		errorLabel_->hide();
		updateCreate();
	});
	c->addWidget(nameEdit_);
	errorLabel_ = innerLabel(card, QString(), 12, 500, color::overlay);
	errorLabel_->hide();
	c->addWidget(errorLabel_);
	body()->addWidget(card);
	body()->addWidget(label(this, lt("Laycue.Layout.WhatHappens"), 12, 400, color::textTertiary));

	auto *footer = new QWidget(this);
	auto *row = new QHBoxLayout(footer);
	row->setContentsMargins(size::shadowMargin, 4, size::shadowMargin, 4);
	createButton_ = button(footer, lt("Laycue.Layout.Create"), "laycuePrimary");
	createButton_->setMinimumHeight(size::touch);
	connect(createButton_, &QAbstractButton::clicked, this, &NewLayoutPage::create);
	row->addWidget(createButton_, 1);
	setFooter(footer);

	if (editing_) {
		splitFor_ = template_;
		split_ = existing_.split > 0 ? existing_.split : defaultSplit(layoutTemplates()[template_]);
		chosen_.resize(layoutTemplates()[template_].shapes.size());
		for (size_t i = 0; i < chosen_.size() && i < existing_.sources.size(); ++i) {
			chosen_[i] = {existing_.sources[i].uuid, existing_.sources[i].name, QString()};
			if (!existing_.wordsUuid.empty() && chosen_[i].uuid == existing_.wordsUuid)
				chosen_[i] = {kWords, lt("Laycue.Layout.Words").toStdString(), QString()};
		}
		words_ = existing_.words;
		wordsPicked_ = true;
		fitSeg_->setCurrent(existing_.fit == FitMode::Whole ? 1 : 0);
		follow_ = existing_.follow;
		nameEdited_ = true;
		settingName_ = true;
		nameEdit_->setText(QString::fromStdString(existing_.name));
		settingName_ = false;
		background_ = existing_.backdropPicture;
		movingSeg_->setCurrent(existing_.animated ? 1 : 0);
		clearSwitch_->setOn(existing_.keepClear);
		blurSwitch_->setOn(existing_.backdrop == Backdrop::Blurred);
		backgroundSeg_->setCurrent(existing_.backdrop == Backdrop::Bible ? kBible
					   : background_.empty()                 ? kNone
										 : kPicture);
		showBackground();
		createButton_->setText(lt("Laycue.Layout.SaveChanges"));
	}
	selectTemplate(template_);
}

void NewLayoutPage::selectTemplate(int index)
{
	const auto &all = layoutTemplates();
	if (index < 0 || index >= int(all.size()))
		return;
	template_ = index;
	if (splitFor_ != index) {
		split_ = defaultSplit(all[index]); // a new shape starts with its own proportion
		splitFor_ = index;
	}
	if (shapeLabel_)
		shapeLabel_->setText(lt("Laycue.Layout.ShapeIs").arg(lt(all[index].nameKey)));
	for (size_t i = 0; i < cards_.size(); ++i)
		cards_[i]->setChecked(int(i) == index);
	const bool speaker = std::string(all[index].id) == "speaker-and-slides";
	if (!editing_)
		follow_ = speaker ? 0 : -1;       // this shape is made for it; elsewhere it is asked for
	chosen_.resize(all[index].shapes.size()); // keeps what was chosen for the slots that still exist
	if (speaker && !editing_) {
		suggest();
		if (backgroundSeg_->current() == kNone) { // slides rarely fill their part: no black bars beside them
			backgroundSeg_->setCurrent(kBible);
			showBackground();
		}
	}
	if (!nameEdited_) {
		settingName_ = true;
		nameEdit_->setText(lt(all[index].nameKey));
		settingName_ = false;
	}
	rebuildSlotRows();
	showSplit();
	showFollow();
	showWords();
	updateCreate();
}

int NewLayoutPage::wordsSlot() const
{
	for (size_t i = 0; i < chosen_.size(); ++i) {
		if (chosen_[i].uuid == kWords)
			return int(i);
	}
	return -1;
}

void NewLayoutPage::showWords()
{
	const LayoutTemplate &shape = layoutTemplates()[template_];
	const int usual = partForWords(shape, follow_);
	wordsBox_->setVisible(usual >= 0 && wordsSlot() < 0 && obs_source_get_display_name(slides::kWordsId));
	if (!wordsPicked_)
		words_ = usual;
	if (usual < 0)
		words_ = -1;
	QStringList names{lt("Laycue.Layout.WordsLower")};
	for (const SlotShape &part : shape.shapes)
		names << lt(part.nameKey);
	wordsSeg_->setItems(names);
	wordsSeg_->setCurrent(std::clamp(words_, -1, int(shape.shapes.size()) - 1) + 1);
}

void NewLayoutPage::showFollow()
{
	const LayoutTemplate shape = withSplit(layoutTemplates()[template_], split_);
	followParts_.clear();
	QStringList names{lt("Laycue.Layout.FollowOff")};
	for (int i = 0; i < int(shape.shapes.size()); ++i) {
		if (!canFollow(shape, i))
			continue;
		followParts_.push_back(i);
		names << lt(shape.shapes[size_t(i)].nameKey);
	}
	if (followParts_.size() == 1)
		names[1] = lt("Laycue.Layout.FollowOn"); // only one part it can be: no need to name it
	followBox_->setVisible(!followParts_.empty() && shape.shapes.size() == 2);
	const auto at = std::find(followParts_.begin(), followParts_.end(), follow_);
	if (at == followParts_.end())
		follow_ = -1;
	followSeg_->setItems(names);
	followSeg_->setCurrent(follow_ < 0 ? 0 : int(at - followParts_.begin()) + 1);
}

bool NewLayoutPage::isCamera(const std::string &uuid) const
{
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.c_str());
	const std::string id = str(source ? obs_source_get_unversioned_id(source) : nullptr);
	for (const char *camera :
	     {"dshow_input", "av_capture_input", "macos-avcapture", "v4l2_input", "decklink-input", "ndi_source"}) {
		if (id == camera)
			return true;
	}
	return false;
}

void NewLayoutPage::suggest()
{
	if (chosen_.size() < 2)
		return;
	for (const Choice &c : available_) {
		if (chosen_[0].uuid.empty() && isCamera(c.uuid))
			chosen_[0] = c;
		if (chosen_[1].uuid.empty() && isSlides(c.uuid))
			chosen_[1] = c;
	}
}

void NewLayoutPage::showSplit()
{
	const LayoutTemplate &shape = layoutTemplates()[template_];
	splitBox_->setVisible(hasSplit(shape));
	if (!hasSplit(shape))
		return;
	splitValue_->setText(lt("Laycue.Layout.SplitValue").arg(split_).arg(100 - split_));
}

void NewLayoutPage::moveSlot(int from, int to)
{
	if (from < 0 || to < 0 || from >= int(chosen_.size()) || to >= int(chosen_.size()))
		return;
	std::swap(chosen_[from], chosen_[to]); // the sources trade places; the parts keep their shape
	rebuildSlotRows();
	updateCreate();
}

void NewLayoutPage::rebuildSlotRows()
{
	clear(slotsHost_->layout());
	auto *layout = static_cast<QVBoxLayout *>(slotsHost_->layout());
	const LayoutTemplate &shape = layoutTemplates()[template_];
	for (size_t i = 0; i < shape.shapes.size(); ++i) {
		auto *row = new QWidget(slotsHost_);
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(0, 0, 0, 0);
		h->setSpacing(size::gapSmall);
		h->addWidget(innerLabel(row, lt(shape.shapes[i].nameKey), 13, 600, color::cream), 2);
		const bool set = !chosen_[i].uuid.empty();
		auto *pick = button(row, set ? QString::fromStdString(chosen_[i].name) : lt("Laycue.Layout.Choose"),
				    "laycueSecondary"); // the one filled button on this page is "Make this layout"
		pick->setToolTip(lt("Laycue.Layout.ChooseTip"));
		connect(pick, &QAbstractButton::clicked, this, [this, i, pick]() { chooseFor(int(i), pick); });
		h->addWidget(pick, 3);
		if (shape.shapes.size() > 1) {
			auto *up = button(row, QStringLiteral("\u2191"), "laycueSecondary");
			up->setAccessibleName(lt("Laycue.Layout.MoveUp"));
			up->setEnabled(i > 0);
			connect(up, &QAbstractButton::clicked, this, [this, i]() { moveSlot(int(i), int(i) - 1); });
			h->addWidget(up);
			auto *down = button(row, QStringLiteral("\u2193"), "laycueSecondary");
			down->setAccessibleName(lt("Laycue.Layout.MoveDown"));
			down->setEnabled(i + 1 < shape.shapes.size());
			connect(down, &QAbstractButton::clicked, this, [this, i]() { moveSlot(int(i), int(i) + 1); });
			h->addWidget(down);
		}
		layout->addWidget(row);
	}
}

void NewLayoutPage::chooseFor(int slot, QAbstractButton *anchor)
{
	QMenu menu(this);
	if (available_.empty()) {
		menu.addAction(lt("Laycue.Layout.NoSources"))->setEnabled(false);
	}
	QAction *none = menu.addAction(lt("Laycue.Layout.Empty"));
	menu.addSeparator();
	std::vector<QAction *> actions;
	for (const Choice &c : available_) {
		QString text = QString::fromStdString(c.name);
		if (!c.kind.isEmpty())
			text += QStringLiteral("  ·  ") + c.kind;
		actions.push_back(menu.addAction(text));
	}
	QAction *picked = menu.exec(anchor->mapToGlobal(QPoint(0, anchor->height())));
	if (!picked || slot < 0 || slot >= int(chosen_.size()))
		return;
	if (picked == none) {
		chosen_[slot] = Choice();
	} else {
		for (size_t i = 0; i < actions.size(); ++i) {
			if (actions[i] == picked)
				chosen_[slot] = available_[i];
		}
	}
	for (int i = 0; i < int(chosen_.size()); ++i) {
		if (i != slot && chosen_[slot].uuid == kWords && chosen_[i].uuid == kWords)
			chosen_[i] = Choice(); // one part is enough for them
	}
	rebuildSlotRows();
	showWords();
	updateCreate();
}

void NewLayoutPage::updateCreate()
{
	const bool any = std::any_of(chosen_.begin(), chosen_.end(), [](const Choice &c) { return !c.uuid.empty(); });
	createButton_->setEnabled(any && !nameEdit_->text().trimmed().isEmpty());
}

void NewLayoutPage::showBackground()
{
	const int kind = backgroundSeg_->current();
	backgroundRow_->setVisible(kind == kPicture);
	movingSeg_->setVisible(kind != kNone);
	clearRow_->setVisible(kind != kNone);
	QImage picture;
	if (kind == kBible) {
		picture = bibleBackdrop(320, 180);
		backgroundLabel_->setText(lt("Laycue.Layout.BackgroundBibleHint"));
	} else if (kind == kPicture && !background_.empty()) {
		picture = QImage(QString::fromStdString(background_));
		if (blurSwitch_->isChecked())
			picture = slides::softPicture(picture, QSize(320, 180));
		backgroundLabel_->setText(QFileInfo(QString::fromStdString(background_)).fileName());
	} else {
		backgroundLabel_->setText(
			lt(kind == kPicture ? "Laycue.Layout.BackgroundPickHint" : "Laycue.Layout.BackgroundHint"));
	}
	backgroundPicture_->setVisible(!picture.isNull());
	if (!picture.isNull()) {
		const QImage cover =
			picture.scaled(QSize(320, 180), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
		QPixmap shown =
			QPixmap::fromImage(cover.copy((cover.width() - 320) / 2, (cover.height() - 180) / 2, 320, 180));
		shown.setDevicePixelRatio(2);
		backgroundPicture_->setPixmap(shown);
	}
}

void NewLayoutPage::chooseBackground()
{
	const QString file = QFileDialog::getOpenFileName(this, lt("Laycue.Layout.BackgroundChoose"), QString(),
							  lt("Laycue.Layout.PictureFiles"));
	if (file.isEmpty())
		return;
	if (loadImageFile(file.toStdString()).empty()) {
		errorLabel_->setText(lt("Laycue.Layout.BackgroundFailed"));
		errorLabel_->show();
		return;
	}
	errorLabel_->hide();
	background_ = file.toStdString();
	showBackground();
}

void NewLayoutPage::create()
{
	const QString name = nameEdit_->text().trimmed();
	if (name.isEmpty())
		return;
	const LayoutTemplate &shape = layoutTemplates()[template_];

	Layout layout;
	layout.id = editing_ ? existing_.id : newLayoutId(app_.config());
	layout.name = name.toStdString();
	if (editing_) { // the same scene and pictures, changed in place
		layout.sceneUuid = existing_.sceneUuid;
		layout.sceneName = existing_.sceneName;
		layout.backgroundUuid = existing_.backgroundUuid;
		layout.frameUuid = existing_.frameUuid;
		layout.framePath = existing_.framePath;
		layout.wordsUuid = existing_.wordsUuid;
	}
	layout.words = wordsSlot() >= 0 ? wordsSlot() : words_;
	OBSSourceAutoRelease words; // held until the layout's scene has it
	if (layout.words < 0) {
		layout.wordsUuid.clear();
	} else if (wordsSlot() >= 0 && layout.wordsUuid.empty()) {
		words = obs_source_create(slides::kWordsId, freeSourceName("Laycue words · " + layout.name).c_str(),
					  nullptr, nullptr);
		slides::fillPart(words, packs::currentLook().scripture);
		layout.wordsUuid = str(words ? obs_source_get_uuid(words) : nullptr);
	}
	layout.split = hasSplit(shape) && split_ != defaultSplit(shape) ? split_ : 0;
	layout.templateId = shape.id;
	layout.fit = fitSeg_->current() == 0 ? FitMode::Fill : FitMode::Whole;
	layout.follow = canFollow(withSplit(shape, split_), follow_) ? follow_ : -1;
	OBSSourceAutoRelease slides; // held until the layout's scene has it
	for (Choice &c : chosen_) {
		if (c.uuid == kNewSlides) {
			slides = obs_source_create("laycue_slides", freeSourceName(c.name).c_str(), nullptr, nullptr);
			c.uuid = str(slides ? obs_source_get_uuid(slides) : nullptr);
		}
		layout.sources.push_back({c.uuid == kWords ? layout.wordsUuid : c.uuid, c.name});
	}

	const int kind = backgroundSeg_->current();
	layout.backdrop = kind == kBible             ? Backdrop::Bible
			  : blurSwitch_->isChecked() ? Backdrop::Blurred
						     : Backdrop::Picture;
	layout.animated = kind != kNone && movingSeg_->current() == 1;
	layout.backdropPicture = kind == kPicture ? background_ : std::string();
	layout.keepClear = clearSwitch_->isChecked();
	measureTopRoom(layout); // nothing yet in a new one
	if (!drawLayoutPictures(layout)) {
		errorLabel_->setText(lt("Laycue.Layout.BackgroundFailed"));
		errorLabel_->show();
		return;
	}
	if (layout.background.empty()) {
		layout.backgroundUuid.clear(); // the background and frames come out of the scene
		layout.frameUuid.clear();
	}
	if (editing_ && layout.name != existing_.name)
		renameLayoutScene(existing_, layout.name);

	const LayoutBuildResult result = buildLayoutScene(layout, editing_ ? &existing_ : nullptr);
	if (!result.ok) {
		errorLabel_->setText(lt("Laycue.Layout.Failed"));
		errorLabel_->show();
		return;
	}
	app_.modify([&](Config &config) {
		for (Layout &l : config.layouts) {
			if (editing_ && l.id == result.layout.id) {
				l = result.layout;
				return;
			}
		}
		config.layouts.push_back(result.layout);
	});
	emit created(result.layout.sceneUuid, name);
	emit backRequested();
}

} // namespace laycue::ui

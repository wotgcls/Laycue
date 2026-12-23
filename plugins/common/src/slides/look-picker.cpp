#include "slides/look-picker.hpp"

#include "packs/colour-theme.hpp"
#include "packs/pack-file.hpp"
#include "packs/pack-link.hpp"
#include "packs/pack-window.hpp"
#include "packs/theme-bar.hpp"
#include "slides/slide-preview.hpp"
#include "ui/controls.hpp"
#include "ui/look-gallery.hpp"
#include "ui/pages/helpers.hpp"
#include "ui/text.hpp"
#include "ui/tokens.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace laycue::slides {

using namespace laycue::ui;
using namespace laycue::ui::page;

namespace {
const QString kPack = QStringLiteral("pack:");
const QString kLook = QStringLiteral("look:");
} // namespace

LookPicker::LookPicker(Kind kind, const QStringList &names, QWidget *parent)
	: QWidget(parent),
	  kind_(kind),
	  names_(names)
{
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(size::shadowMargin, 0, size::shadowMargin, 0);
	v->setSpacing(size::gapSmall);
	auto *head = new QHBoxLayout();
	head->addWidget(innerLabel(this, lt("Laycue.Packs.Looks"), 14, 700, color::cream), 1);
	auto *more = button(this, lt("Laycue.Packs.Button"), "laycueLink");
	connect(more, &QAbstractButton::clicked, this, []() { packs::openPackWindow(); });
	head->addWidget(more);
	v->addLayout(head);
	const char *own = kind_ == Kind::Lyrics ? "lyrics" : "scripture";
	bar_ = new packs::ThemeBar(own, this);
	v->addWidget(bar_);
	gallery_ = new LookGallery(124, 16.0 / 9.0, this);
	connect(gallery_, &LookGallery::chosen, this, [this](const QString &id) {
		if (id.startsWith(kLook)) {
			const QStringList others = bar_->otherParts();
			packs::rememberLook(bar_->parts());
			emit lookChosen(id.mid(kLook.size()).toInt());
			if (!others.isEmpty()) { // the ones that are ticked take on its colours
				const packs::ThemePack now = packs::currentLook();
				packs::dressParts(
					packs::spread(kind_ == Kind::Lyrics ? now.lyrics : now.scripture, now), others);
			}
			return;
		}
		for (const packs::ThemePack &pack : packs_) {
			if (kPack + QString::fromStdString(pack.id) == id) {
				const packs::ThemePack chosen = pack;
				bar_->apply(chosen); // heard below, by this panel too
				return;
			}
		}
	});
	v->addWidget(gallery_);
	packs_ = packs::allPacks();
	packs::onPackApplied(this, own, [this](const packs::ThemePack &pack) {
		packs_ = packs::allPacks(); // it may have been installed a moment ago
		rebuild();
		emit packChosen(pack);
	});
}

void LookPicker::setStyles(const std::vector<SlideStyle> &styles)
{
	if (styles_.size() == styles.size()) {
		for (size_t i = 0; i < styles.size(); ++i) {
			if (styles[i] != styles_[i]) {
				styles_[i] = styles[i];
				gallery_->redraw(kLook + QString::number(i));
			}
		}
		return;
	}
	styles_ = styles;
	rebuild();
}

void LookPicker::rebuild()
{
	const bool song = kind_ == Kind::Lyrics;
	const QString text = song ? lt("Laycue.Packs.SampleSong").replace(QStringLiteral("\\n"), QStringLiteral("\n"))
				  : lt("Laycue.Packs.SampleVerse");
	const QString caption = song ? QString() : lt("Laycue.Packs.SampleReference");
	QList<LookGallery::Item> items;
	for (const packs::ThemePack &pack : packs_) {
		const SlideStyle style = song ? pack.lyrics : pack.scripture;
		items.append({kPack + QString::fromStdString(pack.id), QString::fromStdString(pack.name), QString(),
			      [style, text, caption](const QSize &size) {
				      return previewSlide(style, text, caption, size);
			      }});
	}
	for (int i = 0; i < names_.size() && i < int(styles_.size()); ++i) {
		items.append({kLook + QString::number(i), names_[i], QString(),
			      [this, i, text, caption](const QSize &size) { // reads the style when drawn: it can change
				      return previewSlide(styles_[size_t(i)], text, caption, size);
			      }});
	}
	const QString current = gallery_->current();
	gallery_->setItems(items);
	gallery_->setCurrent(current);
}

void LookPicker::setCurrentLook(int index)
{
	gallery_->setCurrent(kLook + QString::number(index));
}

void LookPicker::setCurrentPack(const std::string &id)
{
	gallery_->setCurrent(kPack + QString::fromStdString(id));
}

SlideStyle LookPicker::styleFrom(const packs::ThemePack &pack, const SlideStyle &now) const
{
	SlideStyle style = kind_ == Kind::Lyrics ? pack.lyrics : pack.scripture;
	if (style.badge.empty())
		style.badge = now.badge;
	return style;
}

bool LookPicker::originalOf(const std::string &packId, SlideStyle &out) const
{
	for (const packs::ThemePack &pack : packs_) {
		if (pack.id == packId) {
			out = kind_ == Kind::Lyrics ? pack.lyrics : pack.scripture;
			return true;
		}
	}
	return false;
}

} // namespace laycue::slides

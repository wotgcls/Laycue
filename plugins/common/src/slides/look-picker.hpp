// The looks a panel offers, as pictures: the theme packs first, then the panel's own looks. Shared by Lyrics and
// Scripture. It also listens for a pack chosen in another panel, so everything changes together.
#pragma once

#include "packs/theme-pack.hpp"
#include "slides/slide-style.hpp"

#include <QStringList>
#include <QWidget>

#include <vector>

namespace laycue::ui {
class LookGallery;
} // namespace laycue::ui
namespace laycue::packs {
class ThemeBar;
} // namespace laycue::packs

namespace laycue::slides {

class LookPicker : public QWidget {
	Q_OBJECT

public:
	enum class Kind { Lyrics, Scripture };

	// `names` are the panel's own looks, in the same order as the styles given to setStyles().
	LookPicker(Kind kind, const QStringList &names, QWidget *parent = nullptr);

	void setStyles(const std::vector<SlideStyle> &styles); // each look as the operator has changed it
	void setCurrentLook(int index);
	void setCurrentPack(const std::string &id);

	// The pack's look for this panel, keeping the church's logo when the pack brings none.
	SlideStyle styleFrom(const packs::ThemePack &pack, const SlideStyle &now) const;
	// The look a pack started with. False if the pack is gone.
	bool originalOf(const std::string &packId, SlideStyle &out) const;

signals:
	void lookChosen(int index);
	void packChosen(const laycue::packs::ThemePack &pack);

private:
	void rebuild();

	Kind kind_;
	QStringList names_;
	std::vector<SlideStyle> styles_;
	std::vector<packs::ThemePack> packs_;
	ui::LookGallery *gallery_ = nullptr;
	packs::ThemeBar *bar_ = nullptr; // colours, Randomize and which parts change
};

} // namespace laycue::slides

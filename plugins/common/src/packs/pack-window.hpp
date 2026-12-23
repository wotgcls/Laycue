// The Theme packs window: every pack as a picture, one button to dress the whole service in it, and the ways to share
// packs: save your own look, open a pack file, get more.
#pragma once

#include "packs/pack-catalog.hpp"
#include "packs/theme-pack.hpp"

#include <QDialog>

#include <vector>

class QLabel;

namespace laycue::ui {
class ActionButton;
class LookGallery;
} // namespace laycue::ui

namespace laycue::packs {

class ThemeBar;

class PackWindow : public QDialog {
	Q_OBJECT

public:
	explicit PackWindow(QWidget *parent = nullptr);

private:
	void reload(const std::string &select);
	void selectionChanged();
	void use();
	void saveMine();
	void openFile();
	void getMore();
	void share();
	void removeSelected();
	void say(const QString &text);
	const ThemePack *selected() const;
	int selectedDownload() const; // index in more_, or -1

	std::vector<ThemePack> packs_;
	std::vector<CatalogEntry> more_;
	Catalog catalog_;
	ui::LookGallery *gallery_ = nullptr;
	ui::ActionButton *use_ = nullptr;
	ui::ActionButton *share_ = nullptr;
	ui::ActionButton *remove_ = nullptr;
	QLabel *message_ = nullptr;
	ThemeBar *bar_ = nullptr;
};

// Opens the window, or brings it forward when it is already open.
void openPackWindow();

} // namespace laycue::packs

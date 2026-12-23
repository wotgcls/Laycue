// The Laycue Scripture panel: pick a version, type a reference the EasyWorship way ("jn" Space "3" Space
// "16" Enter), and the verse goes on screen. Next and Previous walk the verses; saved scriptures come back with
// one tap.
#pragma once

#include "core/bible.hpp"
#include "store/scripture-io.hpp"
#include "update/updater.hpp"

#include <QTimer>
#include <QWidget>

#include <memory>
#include <string>
#include <vector>

// The plugin version string (defined in plugin-support.c). Declared here rather than including plugin-support.h,
// which clashes with OBS's own logging declarations when included before them.
extern "C" const char *PLUGIN_VERSION;

class QLabel;
class QLineEdit;
class QScrollArea;
class QVBoxLayout;

namespace laycue::ui {
class RowButton;
class Segmented;
class ActionButton;
} // namespace laycue::ui

namespace laycue::slides {
class StyleEditor;
class QuickBar;
} // namespace laycue::slides

namespace laycue::slides {
class LookPicker;
} // namespace laycue::slides

namespace laycue::packs {
struct ThemePack;
} // namespace laycue::packs

namespace laycue::scripture {

class ReferenceBox;
class ListenCard;

class ScriptureDock : public QWidget {
	Q_OBJECT

public:
	explicit ScriptureDock(QWidget *parent = nullptr);
	~ScriptureDock() override;

	void runHotkey(int index); // 0 show/hide, 1 next, 2 previous, 3 the newest verse heard
	// The source clicked in the Sources list: bring this panel forward, ready with its type box.
	void bringForward();

private:
	void build();
	void chooseVersion();
	bool useVersion(const VersionFile &version);
	void typed();
	void go(); // Enter: show what is typed, or search for it when it isn't a reference
	void search();
	void chooseMode(int index); // the type box works as a reference or as a word search
	void showVerse(const Reference &ref);
	void toggleShown();
	void step(int direction);
	void push(); // writes the current verse into the layer
	void rebuildVerses();
	void browseTo(const Reference &ref); // shows a typed reference in the list, without putting it up
	void rebuildSaved();
	void updateStatus();
	void useTemplate(int index);
	void showTemplates();
	void usePack(const packs::ThemePack &pack);
	slides::SlideStyle originalLook() const; // the look in use before the operator changed it
	void save();
	void toast(const QString &text);

	ScriptureSettings settings_;
	VersionFile version_;
	std::shared_ptr<const Bible> bible_;
	Reference current_; // the verse on screen (or ready)
	Reference viewing_; // the chapter the list shows, and the verse typed in the box (it follows the typing)
	bool shown_ = false;
	std::string sourceName_;
	// A phrase typed in the box, shown as a list of the verses that hold it until one is picked.
	bool searching_ = false;
	std::string searchQuery_;
	std::vector<Reference> searchResults_;
	bool searchMode_ = false;   // the chosen behaviour of the type box (search words or references)
	QTimer searchTimer_;        // in search mode, the words are looked up a moment after the last key
	std::string phrase() const; // what is typed, in whichever box the mode shows

	ui::RowButton *versionRow_ = nullptr;
	QLabel *presence_ = nullptr;
	QLabel *status_ = nullptr;
	ListenCard *listen_ = nullptr; // "Listen for verses": suggests the ones the speaker names
	ReferenceBox *input_ = nullptr;
	ui::Segmented *mode_ = nullptr;       // Reference / Search, above the type box
	QLineEdit *searchInput_ = nullptr;    // plain text, shown in Search mode
	QScrollArea *versesScroll_ = nullptr; // the chapter scrolls inside the card; the box and buttons stay put
	QLabel *hint_ = nullptr;
	QLabel *referenceLabel_ = nullptr; // "John 3:16 (KJV)" above the verses
	QWidget *versesBox_ = nullptr;
	QVBoxLayout *versesLayout_ = nullptr;
	ui::ActionButton *showButton_ = nullptr;
	slides::QuickBar *quick_ = nullptr;               // full screen / lower third, background
	void applyQuick(const slides::SlideStyle &style); // a quick-strip change to the look in use
	void refreshQuick();
	slides::LookPicker *looks_ = nullptr; // theme packs and looks, as pictures
	slides::StyleEditor *editor_ = nullptr;
	ui::RowButton *editRow_ = nullptr;
	QVBoxLayout *savedLayout_ = nullptr;
	QLabel *toast_ = nullptr;
	QTimer toastTimer_;
	laycue::update::Updater updater_{QString::fromUtf8(PLUGIN_VERSION)}; // "Check for updates" card
	QTimer pollTimer_;
};

} // namespace laycue::scripture

// The Laycue Lyrics panel: type a song's name, pick it, and its lines go on screen two at a time. Songs can be
// written, pasted, edited and imported (OpenLyrics XML or text).
#pragma once

#include "core/online.hpp"
#include "core/song.hpp"
#include "store/lyrics-io.hpp"
#include "update/updater.hpp"

#include <QTimer>
#include <QWidget>

#include <string>
#include <vector>

// The plugin version string (defined in plugin-support.c). Declared here rather than including plugin-support.h,
// which clashes with OBS's own logging declarations when included before them.
extern "C" const char *PLUGIN_VERSION;

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QScrollArea;
class QStackedWidget;
class QVBoxLayout;

namespace laycue::ui {
class ActionButton;
class RowButton;
class Segmented;
class Switch;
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

namespace laycue::lyrics {

class OnlineSearch;

class LyricsDock : public QWidget {
	Q_OBJECT

public:
	explicit LyricsDock(QWidget *parent = nullptr);
	~LyricsDock() override;

	void runHotkey(int index); // 0 show/hide, 1 next, 2 previous
	// The source clicked in the Sources list: bring this panel forward, ready with its words box.
	void bringForward();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	QWidget *buildMain();
	QWidget *buildEditor();
	void searched();
	void openSong(size_t index);
	void showSlide(int index);
	void toggleShown();
	void step(int direction);
	void push();
	void rebuildResults();
	void fillResults();
	void shareRoom(); // between the results and the open song's lines
	void rebuildSlides();
	void updateStatus();
	void edit(bool newSong);
	void saveEdit();
	void deleteSong();
	void importSong();
	void searchOnline();
	void addWebRow(const QString &query); // any song on the web: open the browser, then pick up the copied words
	void openWeb(const QString &title, const QString &address);
	void checkCopied();                    // while waiting: have a song's words been copied?
	void pasteWords(const QString &title); // a new song from the words on the clipboard
	void addOnline(size_t index);
	void addFound(const OnlineSong &found);
	void useTemplate(int index);
	void showTemplates();
	void usePack(const packs::ThemePack &pack);
	slides::SlideStyle originalLook() const; // the look in use before the operator changed it
	void toast(const QString &text);
	int songIndex() const; // the open song in songs_, or -1

	std::vector<Song> songs_;
	LyricsSettings settings_;
	std::string songId_; // the open song
	std::vector<LyricSlide> slides_;
	int slide_ = -1; // the slide on screen (or ready)
	bool shown_ = false;
	std::string sourceName_;
	bool editingNew_ = false;
	OnlineSearch *online_ = nullptr;
	QString onlineQuery_; // the query the online results belong to
	bool onlineBusy_ = false;
	QString onlineError_;
	std::vector<OnlineSong> onlineResults_;
	// The clipboard is looked at only after the operator opened a lyrics page from here, for ten minutes at most.
	QString webTitle_;  // the song being looked for; empty when not waiting
	QString webBefore_; // what was on the clipboard then
	QTimer webTimer_;

	QStackedWidget *stack_ = nullptr;
	QLabel *status_ = nullptr;
	QLabel *presence_ = nullptr;
	QLineEdit *search_ = nullptr;
	QVBoxLayout *resultsLayout_ = nullptr;
	QWidget *resultsBox_ = nullptr;
	QLabel *songTitle_ = nullptr;
	QVBoxLayout *slidesLayout_ = nullptr;
	QScrollArea *resultsScroll_ = nullptr;
	QScrollArea *slidesScroll_ = nullptr; // the song's lines, scrolling inside the card
	ui::ActionButton *showButton_ = nullptr;
	ui::Switch *songNameSwitch_ = nullptr; // the song's name rides with the lyrics, or it does not
	slides::LookPicker *looks_ = nullptr;  // theme packs and looks, as pictures
	slides::StyleEditor *editor_ = nullptr;
	ui::RowButton *editRow_ = nullptr;
	QLineEdit *editTitle_ = nullptr;
	QLineEdit *editAuthor_ = nullptr;
	QPlainTextEdit *editText_ = nullptr;
	ui::Segmented *editLines_ = nullptr;              // 1 to 6 lines on each slide
	slides::QuickBar *quick_ = nullptr;               // lines, full screen / lower third, background
	void applyQuick(const slides::SlideStyle &style); // a quick-strip change to the look in use
	void refreshQuick();
	ui::ActionButton *deleteButton_ = nullptr;
	QLabel *toast_ = nullptr;
	QTimer toastTimer_;
	laycue::update::Updater updater_{QString::fromUtf8(PLUGIN_VERSION)}; // "Check for updates" card
	QTimer pollTimer_;
};

} // namespace laycue::lyrics

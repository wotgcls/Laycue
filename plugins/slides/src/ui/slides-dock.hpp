// The Laycue Slides panel: open a PowerPoint, click a slide, and it is on the stream. A second page holds the graphics
// that stay up through the service.
#pragma once

#include "store/deck-import.hpp"
#include "store/deck-io.hpp"

#include <QTimer>
#include <QWidget>

#include <string>
#include <vector>

class QLabel;

namespace laycue::ui {
class ActionButton;
class LookGallery;
class RowButton;
} // namespace laycue::ui

namespace laycue::present {

class GraphicsPage;

class SlidesDock : public QWidget {
	Q_OBJECT

public:
	explicit SlidesDock(QWidget *parent = nullptr);
	~SlidesDock() override;

	void runHotkey(int index); // 0 show/hide, 1 next, 2 previous
	void bringForward();

protected:
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	QWidget *buildSlides(QWidget *parent);
	QWidget *buildFooter(QWidget *parent);
	void chooseFiles();
	void openFiles(const QStringList &files);
	void pickDeck();
	void openDeck(const std::string &id, int slide);
	void removeDeck();
	void select(int slide);
	void step(int direction);
	void toggleShown();
	void push();
	void refreshDeck();
	void updateStatus();
	void toast(const QString &text);
	const Deck *deck() const;

	std::vector<Deck> decks_;
	SlidesSettings settings_;
	int slide_ = -1;
	bool shown_ = false;
	std::string sourceName_;
	DeckImport import_;

	QLabel *presence_ = nullptr;
	QLabel *status_ = nullptr;
	QWidget *welcome_ = nullptr; // before there are any slides
	QWidget *open_ = nullptr;    // the open set
	QLabel *working_ = nullptr;
	ui::RowButton *deckRow_ = nullptr;
	ui::LookGallery *gallery_ = nullptr;
	ui::ActionButton *showButton_ = nullptr;
	GraphicsPage *graphics_ = nullptr;
	QLabel *toast_ = nullptr;
	QTimer toastTimer_;
	QTimer pollTimer_;
};

} // namespace laycue::present

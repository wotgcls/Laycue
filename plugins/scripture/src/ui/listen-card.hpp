// "Listen for verses" in the Bible panel: a switch, the sound to listen to, and up to three verses the speaker named or
// quoted, newest first. Tapping one shows it; nothing goes on screen by itself.
#pragma once

#include "obs/verse-listener.hpp"

#include <QWidget>

class QLabel;
class QVBoxLayout;

namespace laycue::ui {
class RowButton;
class Switch;
} // namespace laycue::ui

namespace laycue::scripture {

class ListenCard : public QWidget {
	Q_OBJECT

public:
	explicit ListenCard(SoundSource source, QWidget *parent = nullptr);

	void setBible(std::shared_ptr<const Bible> bible);
	void shown(const Reference &ref); // a verse went up, from anywhere
	void chooseNewest();

signals:
	void sourceChosen(const SoundSource &source);
	void verseChosen(const Reference &ref);

private:
	void switched(bool on);
	bool chooseSource();
	void refresh();
	void rebuild();
	void showWords();
	void choose(const Reference &ref);

	SoundSource source_;
	std::shared_ptr<const Bible> bible_;
	VerseListener listener_;
	ui::Switch *switch_ = nullptr;
	QLabel *status_ = nullptr;
	ui::RowButton *sourceRow_ = nullptr;
	QLabel *heard_ = nullptr;
	QWidget *box_ = nullptr;
	QVBoxLayout *verses_ = nullptr;
};

} // namespace laycue::scripture

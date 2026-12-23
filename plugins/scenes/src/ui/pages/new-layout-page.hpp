// "New layout": pick a shape (split screen, picture in picture...), choose which source goes in
// each part, name it. Laycue builds a scene of its own for it; nothing else in OBS is touched.
#pragma once

#include "core/config.hpp"
#include "ui/pages/page-frame.hpp"

#include <string>
#include <vector>

class QAbstractButton;
class QGridLayout;
class QLabel;
class QLineEdit;
class QVBoxLayout;

namespace laycue {
class App;
}

namespace laycue::ui {

class Segmented;
class Switch;
class TemplateCard;

class NewLayoutPage : public PageFrame {
	Q_OBJECT

public:
	// `initialTemplate` is the shape already picked on the Layouts tab (-1: show the shapes to choose from).
	// `existing` opens a layout that was made before, to change it (same scene, same name unless edited).
	explicit NewLayoutPage(App &app, int initialTemplate = -1, const Layout *existing = nullptr,
			       QWidget *parent = nullptr);

signals:
	// The layout was made; `sceneUuid` is its scene.
	void created(const std::string &sceneUuid, const QString &name);

private:
	struct Choice {
		std::string uuid;
		std::string name;
		QString kind;
	};

	void selectTemplate(int index);
	void rebuildSlotRows();
	void chooseFor(int slot, QAbstractButton *button);
	void updateCreate();
	void moveSlot(int from, int to);
	void showSplit();
	void showFollow();
	void showWords();
	int wordsSlot() const; // the part that is only for verses and songs, or -1
	void chooseBackground();
	void showBackground();
	void create();

	App &app_;
	int template_ = 1; // side by side is the most common first choice
	std::vector<TemplateCard *> cards_;
	QWidget *slotsHost_ = nullptr;
	QWidget *followBox_ = nullptr;
	Segmented *followSeg_ = nullptr;
	std::vector<int> followParts_; // the part each choice after "Off" stands for
	int follow_ = -1;
	QWidget *wordsBox_ = nullptr;
	Segmented *wordsSeg_ = nullptr; // where verses and songs go: a lower third, or one of the parts
	int words_ = -1;
	bool wordsPicked_ = false;
	Segmented *fitSeg_ = nullptr;
	QLineEdit *nameEdit_ = nullptr;
	QLabel *shapeLabel_ = nullptr;
	QAbstractButton *createButton_ = nullptr;
	QLabel *errorLabel_ = nullptr;
	Segmented *backgroundSeg_ = nullptr;
	QWidget *backgroundRow_ = nullptr;
	Switch *blurSwitch_ = nullptr;
	QLabel *backgroundPicture_ = nullptr;
	QWidget *clearRow_ = nullptr;
	Switch *clearSwitch_ = nullptr;  // room for words and a logo
	Segmented *movingSeg_ = nullptr; // still or animated
	QLabel *backgroundLabel_ = nullptr;
	QWidget *splitBox_ = nullptr;
	QLabel *splitValue_ = nullptr;
	int split_ = 0;     // first part's share in percent for a two-part split
	int splitFor_ = -1; // the template split_ belongs to
	bool editing_ = false;
	Layout existing_;        // the layout being changed, when editing_
	std::string background_; // the chosen picture, or empty
	bool nameEdited_ = false;
	bool settingName_ = false;
	bool isCamera(const std::string &uuid) const;
	void suggest(); // a speaker layout starts with a camera and the slides already in place

	std::vector<Choice> available_;
	std::vector<Choice> chosen_; // one per slot of the selected template (uuid empty = nothing yet)
};

} // namespace laycue::ui

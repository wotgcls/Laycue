// The top of every Laycue panel: the Laycue mark and name, then a row of small pictures with names (Scenes, Songs,
// Bible, Names, Slides, Timer, Stream). Clicking one shows that
// panel in the same place as this one, so you can move between them without opening more panels.
// The other panel takes this panel's place (docked or floating, as this one is), so nothing new opens. A panel
// that is already open, for instance one you dragged out into its own window, stays where it is and comes forward.
#pragma once

#include <QPixmap>
#include <QRect>
#include <QString>
#include <QWidget>

#include <vector>

namespace laycue::ui {

class PackSwitcher : public QWidget {
public:
	explicit PackSwitcher(QWidget *parent);
	QSize sizeHint() const override;

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void showEvent(QShowEvent *event) override;

private:
	struct Chip {
		QString name;
		QWidget *content = nullptr;
		QRect rect;
		bool current = false;
		int place = 0; // its place in the row, and its picture
	};
	void layoutChips();
	QString themesText() const;
	QRect themesRect() const; // "Theme packs", at the right of the name
	QPoint hover_{-1, -1};
	std::vector<Chip> chips_;
	QPixmap mark_; // the Laycue mark, for this panel's light or dark theme
};

// The switcher in a strip with the panel's side margins, for the top of a panel above whatever scrolls.
QWidget *packHeader(QWidget *parent);

} // namespace laycue::ui

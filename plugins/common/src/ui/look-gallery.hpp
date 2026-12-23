// A grid of pictures to choose from: every look is shown as it will appear on the stream, with its name under it.
// Pictures are drawn one at a time after the panel is up, so opening a panel never waits for them.
#pragma once

#include <QImage>
#include <QList>
#include <QString>
#include <QTimer>
#include <QWidget>

#include <functional>

namespace laycue::ui {

class LookGallery : public QWidget {
	Q_OBJECT

public:
	struct Item {
		QString id;
		QString name;
		QString note;                              // a second line under the name; may be empty
		std::function<QImage(const QSize &)> draw; // paints the picture at this size
	};

	// Pictures are at least `minWidth` wide; `aspect` is width over height.
	explicit LookGallery(int minWidth = 128, double aspect = 16.0 / 9.0, QWidget *parent = nullptr);

	void setItems(const QList<Item> &items);
	void setCurrent(const QString &id); // does not emit
	QString current() const { return current_; }
	QRect currentRect() const;      // where the chosen one is, for scrolling it into view
	void redraw(const QString &id); // its look changed

	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override;
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

signals:
	void chosen(const QString &id);
	void opened(const QString &id); // a double click

protected:
	void paintEvent(QPaintEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	bool event(QEvent *event) override;

private:
	struct Cell {
		Item item;
		QImage picture;
		bool drawn = false;
	};
	int columns(int width) const;
	int textHeight() const;
	QRect cellRect(int index, int width) const;
	QRect pictureRect(const QRect &cell) const;
	int at(const QPoint &pos) const;
	void drawNext();
	void choose(int index);

	QList<Cell> cells_;
	QString current_;
	int minWidth_;
	double aspect_;
	int hovered_ = -1;
	QTimer drawTimer_;
};

} // namespace laycue::ui

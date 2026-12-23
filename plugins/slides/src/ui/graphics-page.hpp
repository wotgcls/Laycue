// The Graphics page: the service's theme and the church logo, each with an on/off switch and a place.
#pragma once

#include <QTimer>
#include <QWidget>

#include <string>
#include <vector>

class QVBoxLayout;

namespace laycue::present {

struct Graphic;

class GraphicsPage : public QWidget {
	Q_OBJECT

public:
	explicit GraphicsPage(QWidget *parent = nullptr);

	void add(const QStringList &files);
	static bool accepts(const QString &file); // moving pictures, which can only be a graphic

signals:
	void message(const QString &text);

private:
	void choose();
	void refresh();
	void rebuild(const std::vector<Graphic> &list);
	void addCard(const Graphic &graphic);

	QVBoxLayout *cards_ = nullptr;
	QString shape_; // what the cards show now, so they are only rebuilt when something changed
	QTimer poll_;
};

} // namespace laycue::present

// The strip that changes how things look in one click: colour themes, Randomize, Undo, and which parts change. In the
// Bible, Songs, Names and Timer panels, and in the Theme packs window.
#pragma once

#include "packs/theme-pack.hpp"

#include <QStringList>
#include <QWidget>

#include <vector>

class QAbstractButton;

namespace laycue::ui {
class ActionButton;
} // namespace laycue::ui

namespace laycue::packs {

class ThemeBar : public QWidget {
	Q_OBJECT

public:
	// `own` is the panel's part ("scripture", "lyrics", "title" or "clock"): it always changes, the others when ticked.
	// Empty in the Theme packs window, where all start ticked.
	explicit ThemeBar(const char *own, QWidget *parent = nullptr);

	QStringList parts() const;         // what changes now
	QStringList otherParts() const;    // the same without the panel's own
	void apply(const ThemePack &pack); // dresses the parts that are ticked

signals:
	void changed(const QString &what); // "Randomize" or a colour's name, once it is applied

protected:
	void showEvent(QShowEvent *event) override;

private:
	void refresh();

	struct Part {
		QString id;
		QAbstractButton *pill = nullptr;
	};
	QString own_;
	std::vector<Part> parts_;
	ui::ActionButton *undo_ = nullptr;
};

} // namespace laycue::packs

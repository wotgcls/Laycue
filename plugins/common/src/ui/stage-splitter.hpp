// The top and bottom of a panel with a bar between them: the top (the live controls) starts at its natural height,
// and dragging the bar gives the part below (templates, shots, tabs) more room, or less.
#pragma once

#include <QList>
#include <QSplitter>
#include <QString>

namespace laycue::ui {

// `top` scrolls on its own if it is made shorter than it needs; so does `bottom` when `scrollBottom` is set (leave it
// off when the bottom already scrolls inside). At first the top gets the height it asks for, up to `maxTopShare` of
// the whole.
QSplitter *stageSplitter(QWidget *top, QWidget *bottom, QWidget *parent, bool scrollBottom = false,
			 double maxTopShare = 2.0 / 3.0);

// A panel as a few pages with their names in a row on top, and `footer` (the big Show button) under every page, always
// in view. A page scrolls only if it cannot fit.
struct PanelPage {
	QString name;
	QWidget *content;
};
QWidget *panelPages(const QList<PanelPage> &pages, QWidget *footer, QWidget *parent);

} // namespace laycue::ui

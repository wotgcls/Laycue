// One warning shown at the top of every open Laycue panel, whichever plugin raised it. It lives as a property on OBS's
// main window, so the plugins (separate libraries) all see it. UI thread only.
#pragma once

#include <QString>

class QWidget;

namespace laycue::ui {

void setAlarm(const QString &text); // empty: take it down
QString currentAlarm();

// A red strip that shows itself while there is a warning. Clicking it takes the warning down.
QWidget *alarmStrip(QWidget *parent);

} // namespace laycue::ui

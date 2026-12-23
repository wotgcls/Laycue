// A plain text diary of every stream: started, connection lost, back again, ended on YouTube, stopped. Kept next to
// the plugin's settings so a silent stop can be explained afterwards.
#pragma once

#include <QString>
#include <QStringList>

namespace laycue::network {

void addEvent(const QString &text);
QStringList recentEvents(int count); // newest first
QString eventLogPath();

} // namespace laycue::network

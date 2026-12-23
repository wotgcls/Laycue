#include "store/event-log.hpp"

#include <obs-module.h>
#include <plugin-support.h>
#include <util/platform.h>

#include <QDateTime>
#include <QFile>

namespace laycue::network {

namespace {
constexpr qint64 kMaxBytes = 256 * 1024;

QStringList readLines()
{
	QFile file(eventLogPath());
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
		return {};
	return QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}
} // namespace

QString eventLogPath()
{
	char *path = obs_module_config_path("stream-history.txt");
	const QString result = path ? QString::fromUtf8(path) : QString();
	bfree(path);
	return result;
}

void addEvent(const QString &text)
{
	obs_log(LOG_INFO, "Stream Guard: %s", text.toUtf8().constData());
	const QString path = eventLogPath();
	if (path.isEmpty())
		return;
	char *dir = obs_module_config_path("");
	if (dir)
		os_mkdirs(dir);
	bfree(dir);
	QFile file(path);
	if (file.size() > kMaxBytes) { // keep the newer half
		const QStringList lines = readLines();
		if (file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
			file.write((lines.mid(lines.size() / 2).join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
			file.close();
		}
	}
	if (!file.open(QIODevice::Append | QIODevice::Text))
		return;
	const QString when = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd h:mm:ss"));
	file.write((when + QStringLiteral("  ") + text + QLatin1Char('\n')).toUtf8());
}

QStringList recentEvents(int count)
{
	QStringList lines = readLines();
	QStringList out;
	for (qsizetype i = lines.size(); i-- > 0 && out.size() < count;)
		out << lines[i];
	return out;
}

} // namespace laycue::network

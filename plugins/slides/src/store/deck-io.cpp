#include "store/deck-io.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace laycue::present {

namespace {

QString configPath(const char *name)
{
	char *p = obs_module_config_path(name);
	const QString out = QString::fromUtf8(p ? p : "");
	bfree(p);
	return out;
}

QJsonObject readObject(const QString &path)
{
	QFile file(path);
	return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

bool writeObject(const QString &path, const QJsonObject &object)
{
	QDir().mkpath(QFileInfo(path).absolutePath());
	QSaveFile file(path);
	return file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(object).toJson()) > 0 && file.commit();
}

} // namespace

QString decksFolder()
{
	return configPath("decks");
}

std::vector<Deck> loadDecks()
{
	std::vector<Deck> out;
	const QFileInfoList folders = QDir(decksFolder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
	for (const QFileInfo &folder : folders) {
		const QJsonObject o = readObject(folder.filePath() + QStringLiteral("/deck.json"));
		Deck deck;
		deck.id = folder.fileName().toStdString();
		deck.title = o["title"].toString().toStdString();
		for (const QJsonValue &v : o["slides"].toArray()) {
			// Only pictures inside the deck's own folder.
			const QString path = folder.filePath() + QLatin1Char('/') + QFileInfo(v.toString()).fileName();
			if (QFileInfo::exists(path))
				deck.slides.push_back(path.toStdString());
		}
		if (!deck.slides.empty())
			out.push_back(deck);
	}
	return out;
}

bool saveDeck(const Deck &deck, const QString &folder)
{
	QJsonArray slides;
	for (const std::string &s : deck.slides)
		slides.append(QFileInfo(QString::fromStdString(s)).fileName());
	return writeObject(folder + QStringLiteral("/deck.json"),
			   {{"title", QString::fromStdString(deck.title)}, {"slides", slides}});
}

void deleteDeck(const std::string &id)
{
	const QString name = QString::fromStdString(id);
	if (name.isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')) ||
	    name.startsWith(QLatin1Char('.')))
		return;
	QDir(decksFolder() + QLatin1Char('/') + name).removeRecursively();
}

SlidesSettings loadSettings()
{
	const QJsonObject o = readObject(configPath("slides.json"));
	return {o["deck"].toString().toStdString(), o["slide"].toInt()};
}

void saveSettings(const SlidesSettings &settings)
{
	writeObject(configPath("slides.json"),
		    {{"deck", QString::fromStdString(settings.deck)}, {"slide", settings.slide}});
}

} // namespace laycue::present

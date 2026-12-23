#include "packs/pack-file.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace laycue::packs {

namespace {

constexpr int kFileVersion = 1;
constexpr qint64 kMaxFile = 40 * 1024 * 1024; // a pack with two large pictures is a few MB
constexpr int kMaxPicture = 3840;

QString qs(const std::string &s)
{
	return QString::fromStdString(s);
}

QString colour(uint32_t c)
{
	return QStringLiteral("#%1").arg(c & 0xFFFFFF, 6, 16, QLatin1Char('0')).toUpper();
}

uint32_t colourOf(const QJsonValue &v, uint32_t fallback)
{
	const QString text = v.toString();
	bool ok = false;
	const uint32_t c = text.size() == 7 && text.startsWith(QLatin1Char('#')) ? text.mid(1).toUInt(&ok, 16) : 0;
	return ok ? c : fallback;
}

// A picture as it travels inside the file: no wider than 4K, JPEG unless it has see-through parts.
QString packPicture(const std::string &path)
{
	if (path.empty())
		return QString();
	QImage image(qs(path));
	if (image.isNull())
		return QString();
	if (std::max(image.width(), image.height()) > kMaxPicture)
		image = image.scaled(kMaxPicture, kMaxPicture, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	QByteArray bytes;
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::WriteOnly);
	image.save(&buffer, image.hasAlphaChannel() ? "PNG" : "JPG", image.hasAlphaChannel() ? -1 : 88);
	return QString::fromLatin1(bytes.toBase64());
}

// Writes a picture from the file into the pictures folder, re-saved by us so only a real picture gets through.
std::string unpackPicture(const QString &base64, const QString &folder)
{
	if (base64.isEmpty() || folder.isEmpty())
		return std::string();
	QByteArray bytes = QByteArray::fromBase64(base64.toLatin1());
	QBuffer buffer(&bytes);
	buffer.open(QIODevice::ReadOnly);
	QImageReader reader(&buffer);
	const QSize size = reader.size();
	if (!size.isValid() || size.width() > 8192 || size.height() > 8192)
		return std::string();
	const QImage image = reader.read();
	if (image.isNull())
		return std::string();
	QDir().mkpath(folder);
	const QString name =
		QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(24));
	const QString path = folder + QLatin1Char('/') + name + (image.hasAlphaChannel() ? ".png" : ".jpg");
	if (!QFileInfo::exists(path) && !image.save(path, nullptr, image.hasAlphaChannel() ? -1 : 92))
		return std::string();
	return path.toStdString();
}

QJsonObject styleObject(const slides::SlideStyle &s, bool withPictures)
{
	QJsonObject o{{"layout", s.layout},
		      {"fill", s.fill},
		      {"color1", colour(s.color1)},
		      {"color2", colour(s.color2)},
		      {"color3", colour(s.color3)},
		      {"text", colour(s.text)},
		      {"accent", colour(s.accent)},
		      {"case", s.textCase},
		      {"size", s.sizePercent},
		      {"align", s.align},
		      {"font", s.font},
		      {"decor", s.decor},
		      {"transition", s.transition},
		      {"line", s.line},
		      {"texture", s.texture},
		      {"direction", s.direction},
		      {"life", s.life},
		      {"label", qs(s.label)}};
	if (withPictures) {
		o["pictureData"] = packPicture(s.picture);
		o["badgeData"] = packPicture(s.badge);
	} else {
		o["picture"] = qs(s.picture);
		o["badge"] = qs(s.badge);
	}
	return o;
}

slides::SlideStyle styleOf(const QJsonObject &o, const QString &pictureFolder)
{
	slides::SlideStyle s;
	s.layout = o["layout"].toInt(s.layout);
	s.fill = o["fill"].toInt(s.fill);
	s.color1 = colourOf(o["color1"], s.color1);
	s.color2 = colourOf(o["color2"], s.color2);
	s.color3 = colourOf(o["color3"], s.color3);
	s.text = colourOf(o["text"], s.text);
	s.accent = colourOf(o["accent"], s.accent);
	s.textCase = o["case"].toInt(s.textCase);
	s.sizePercent = o["size"].toInt(s.sizePercent);
	s.align = o["align"].toInt(s.align);
	s.font = o["font"].toInt(s.font);
	s.decor = o["decor"].toInt(s.decor);
	s.transition = o["transition"].toInt(s.transition);
	s.line = o["line"].toInt(s.line);
	s.texture = o["texture"].toInt(s.texture);
	s.direction = o["direction"].toInt(s.direction);
	s.life = o["life"].toInt(s.life);
	s.label = o["label"].toString().toStdString();
	if (pictureFolder.isEmpty()) {
		s.picture = o["picture"].toString().toStdString();
		s.badge = o["badge"].toString().toStdString();
	} else { // from a file: never a path on this computer, only a picture carried inside
		s.picture = unpackPicture(o["pictureData"].toString(), pictureFolder);
		s.badge = unpackPicture(o["badgeData"].toString(), pictureFolder);
	}
	slides::sanitize(s);
	return s;
}

QByteArray readFile(const QString &path)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly) || file.size() > kMaxFile)
		return QByteArray();
	return file.readAll();
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
	QSaveFile file(path); // written whole or not at all
	return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

QString installedPath(const std::string &id)
{
	return packFolder() + QLatin1Char('/') + qs(idFromName(id)) + QStringLiteral(".json");
}

} // namespace

QByteArray toJson(const ThemePack &pack, bool withPictures)
{
	QJsonObject title;
	for (const auto &[key, value] : pack.title)
		title[qs(key)] = qs(value);
	return QJsonDocument(QJsonObject{{"laycuePack", kFileVersion},
					 {"id", qs(pack.id)},
					 {"name", qs(pack.name)},
					 {"note", qs(pack.note)},
					 {"author", qs(pack.author)},
					 {"lyrics", styleObject(pack.lyrics, withPictures)},
					 {"scripture", styleObject(pack.scripture, withPictures)},
					 {"title", title},
					 {"clock", QJsonObject{{"design", pack.clock.design},
							       {"text", colour(pack.clock.text)},
							       {"accent", colour(pack.clock.accent)},
							       {"panel", colour(pack.clock.panel)}}}})
		.toJson(QJsonDocument::Indented);
}

bool fromJson(const QByteArray &json, const QString &pictureFolder, ThemePack &pack, QString &error)
{
	const QJsonObject o = QJsonDocument::fromJson(json).object();
	const int version = o["laycuePack"].toInt(0);
	if (version < 1) {
		error = QStringLiteral("This is not a Laycue theme pack.");
		return false;
	}
	if (version > kFileVersion) {
		error = QStringLiteral("This pack was made with a newer Laycue. Update Laycue, then open it again.");
		return false;
	}
	ThemePack p;
	p.id = o["id"].toString().toStdString();
	p.name = o["name"].toString().toStdString();
	p.note = o["note"].toString().toStdString();
	p.author = o["author"].toString().toStdString();
	p.lyrics = styleOf(o["lyrics"].toObject(), pictureFolder);
	p.scripture = styleOf(o["scripture"].toObject(), pictureFolder);
	const QJsonObject title = o["title"].toObject();
	for (auto it = title.begin(); it != title.end(); ++it)
		p.title[it.key().left(32).toStdString()] = it.value().toString().left(64).toStdString();
	const QJsonObject clock = o["clock"].toObject();
	p.clock.design = clock["design"].toInt(p.clock.design);
	p.clock.text = colourOf(clock["text"], p.clock.text);
	p.clock.accent = colourOf(clock["accent"], p.clock.accent);
	p.clock.panel = colourOf(clock["panel"], p.clock.panel);
	if (!sanitize(p)) {
		error = QStringLiteral("This pack has no name.");
		return false;
	}
	pack = p;
	return true;
}

QByteArray styleToJson(const slides::SlideStyle &style)
{
	return QJsonDocument(styleObject(style, false)).toJson(QJsonDocument::Compact);
}

bool styleFromJson(const QByteArray &json, slides::SlideStyle &style)
{
	const QJsonDocument doc = QJsonDocument::fromJson(json);
	if (!doc.isObject() || doc.object().isEmpty())
		return false;
	style = styleOf(doc.object(), QString());
	return true;
}

QString packFolder()
{
	// Each plugin has its own settings folder; the packs sit beside them, in one all of them can read.
	char *own = obs_module_config_path("");
	const QString folder = QDir(QString::fromUtf8(own ? own : "")).filePath(QStringLiteral("../laycue-packs"));
	bfree(own);
	const QString clean = QDir::cleanPath(folder);
	QDir().mkpath(clean);
	return clean;
}

std::vector<ThemePack> allPacks()
{
	std::vector<ThemePack> all = builtInPacks();
	const QDir folder(packFolder());
	std::vector<ThemePack> added;
	for (const QString &name : folder.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
		ThemePack pack;
		QString error;
		if (!fromJson(readFile(folder.filePath(name)), QString(), pack, error))
			continue;
		bool replaced = false;
		for (ThemePack &existing : all) {
			if (existing.id == pack.id) {
				existing = pack;
				replaced = true;
			}
		}
		if (!replaced)
			added.push_back(pack);
	}
	all.insert(all.begin(), added.begin(), added.end()); // your own come first
	return all;
}

bool isInstalled(const std::string &id)
{
	return QFileInfo::exists(installedPath(id));
}

std::string installPackJson(const QByteArray &json, QString &error)
{
	ThemePack pack;
	if (!fromJson(json, packFolder() + QStringLiteral("/pictures"), pack, error))
		return std::string();
	if (!writeFile(installedPath(pack.id), toJson(pack, false))) {
		error = QStringLiteral("The pack could not be saved on this computer.");
		return std::string();
	}
	return pack.id;
}

std::string installPackFile(const QString &file, QString &error)
{
	const QByteArray bytes = readFile(file);
	if (bytes.isEmpty()) {
		error = QStringLiteral("The file could not be read.");
		return std::string();
	}
	return installPackJson(bytes, error);
}

bool exportPack(const ThemePack &pack, const QString &file, QString &error)
{
	if (writeFile(file, toJson(pack, true)))
		return true;
	error = QStringLiteral("The file could not be saved there.");
	return false;
}

bool removePack(const std::string &id)
{
	return QFile::remove(installedPath(id)); // its pictures stay: a saved look may still use them
}

} // namespace laycue::packs

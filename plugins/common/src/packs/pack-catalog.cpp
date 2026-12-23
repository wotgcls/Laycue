#include "packs/pack-catalog.hpp"

#include "packs/pack-file.hpp"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <memory>

namespace laycue::packs {

namespace {
constexpr const char *kBase = "https://raw.githubusercontent.com/wotgcls/Laycue/main/packs/";
constexpr qsizetype kMaxDownload = 40 * 1024 * 1024;
constexpr int kTimeoutMs = 30000;
} // namespace

Catalog::Catalog(QObject *parent) : QObject(parent), http_(this) {}

void Catalog::get(const QString &name, std::function<void(const QByteArray &, const QString &)> done)
{
	if (reply_) {
		reply_->abort();
		reply_->deleteLater();
	}
	if (!net::Http::secureAvailable()) {
		done(QByteArray(), QStringLiteral("This OBS cannot make secure connections."));
		return;
	}
	QString base = QLatin1String(kBase);
	const QByteArray test = qgetenv("LAYCUE_PACKS_URL"); // a test points this at a server on this computer
	if (test.startsWith("http://127.0.0.1:"))
		base = QString::fromLatin1(test);
	net::Reply *reply = http_.get(QUrl(base + name), {{"User-Agent", "Laycue"}}, kTimeoutMs);
	reply_ = reply;
	auto bytes = std::make_shared<QByteArray>();
	connect(reply, &net::Reply::readyRead, this, [reply, bytes]() {
		bytes->append(reply->readAll());
		if (bytes->size() > kMaxDownload)
			reply->abort();
	});
	connect(reply, &net::Reply::finished, this, [reply, bytes, done]() {
		bytes->append(reply->readAll());
		reply->deleteLater();
		if (reply->failed() || reply->status() != 200) {
			done(QByteArray(),
			     reply->status() == 404
				     ? QStringLiteral("No packs have been published yet.")
				     : QStringLiteral("The packs could not be reached. Check the internet."));
			return;
		}
		done(*bytes, QString());
	});
}

void Catalog::fetch(std::function<void(const std::vector<CatalogEntry> &, const QString &)> done)
{
	get(QStringLiteral("index.json"), [done](const QByteArray &bytes, const QString &error) {
		std::vector<CatalogEntry> entries;
		if (!error.isEmpty()) {
			done(entries, error);
			return;
		}
		static const QRegularExpression safeName(QStringLiteral("^[a-z0-9-]{1,64}\\.laycuepack$"));
		for (const QJsonValue &v : QJsonDocument::fromJson(bytes).object()["packs"].toArray()) {
			const QJsonObject o = v.toObject();
			CatalogEntry entry;
			QString problem;
			entry.file = o["file"].toString();
			entry.sha256 = o["sha256"].toString().toLower();
			if (safeName.match(entry.file).hasMatch() && entry.sha256.size() == 64 &&
			    // The small pictures in the list go through the same checks as a pack's own, into a folder of
			    // their own; a path from the internet is never used.
			    fromJson(QJsonDocument(o["preview"].toObject()).toJson(),
				     packFolder() + QStringLiteral("/previews"), entry.preview, problem)) {
				entries.push_back(entry);
			}
		}
		done(entries, entries.empty() ? QStringLiteral("There are no new packs right now.") : QString());
	});
}

void Catalog::download(const CatalogEntry &entry, std::function<void(const std::string &, const QString &)> done)
{
	get(entry.file, [entry, done](const QByteArray &bytes, const QString &error) {
		if (!error.isEmpty()) {
			done(std::string(), error);
			return;
		}
		const QString hash =
			QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
		if (hash != entry.sha256) {
			done(std::string(), QStringLiteral("The download arrived damaged. Try again."));
			return;
		}
		QString problem;
		const std::string id = installPackJson(bytes, problem);
		done(id, problem);
	});
}

} // namespace laycue::packs

// The packs that can be downloaded: a small list kept in Laycue's own public repository. It is only asked for when the
// operator presses "Get more packs", and a download is checked against the list before it is used.
#pragma once

#include "net/http.hpp"
#include "packs/theme-pack.hpp"

#include <QObject>
#include <QPointer>

#include <functional>
#include <vector>

namespace laycue::packs {

struct CatalogEntry {
	ThemePack preview; // the look, without pictures
	QString file;
	QString sha256;
};

class Catalog : public QObject {
	Q_OBJECT

public:
	explicit Catalog(QObject *parent = nullptr);

	// `done` gets the list, or an error in plain words.
	void fetch(std::function<void(const std::vector<CatalogEntry> &, const QString &error)> done);
	// `done` gets the installed pack's id, or an error.
	void download(const CatalogEntry &entry, std::function<void(const std::string &id, const QString &error)> done);

private:
	void get(const QString &name, std::function<void(const QByteArray &, const QString &error)> done);

	net::Http http_;
	QPointer<net::Reply> reply_;
};

} // namespace laycue::packs

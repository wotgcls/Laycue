// Theme packs as files. A ".laycuepack" is one JSON file that carries its pictures inside it, so it can be sent to
// another church and simply opened. Installed packs live in one folder that every Laycue panel reads.
#pragma once

#include "packs/theme-pack.hpp"

#include <QByteArray>
#include <QString>

#include <vector>

namespace laycue::packs {

// Without pictures inside (a panel telling the others) or with them (a file to share).
QByteArray toJson(const ThemePack &pack, bool withPictures);
// Reads a pack. Pictures inside it are written to `pictureFolder` (nothing is written when it is empty). False, with a
// plain-words `error`, when this isn't a usable pack.
bool fromJson(const QByteArray &json, const QString &pictureFolder, ThemePack &pack, QString &error);

// One look on its own, for panels telling each other what they show now.
QByteArray styleToJson(const slides::SlideStyle &style);
bool styleFromJson(const QByteArray &json, slides::SlideStyle &style);

// Where installed packs are kept (made if missing); shared by every Laycue plugin.
QString packFolder();
// The built-in packs and the installed ones. An installed pack with a built-in's id takes its place.
std::vector<ThemePack> allPacks();
bool isInstalled(const std::string &id); // came from a file, so it can be removed

// Installs the pack in `file`, or saves `pack` as an installed one. The id is empty when it failed.
std::string installPackFile(const QString &file, QString &error);
std::string installPackJson(const QByteArray &json, QString &error);
bool exportPack(const ThemePack &pack, const QString &file, QString &error);
bool removePack(const std::string &id);

} // namespace laycue::packs

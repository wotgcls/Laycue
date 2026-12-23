// What Laycue Scripture remembers between sessions (in OBS's plugin config folder, not the scene collection,
// so saved scriptures stay when you switch collections), and the Bible versions it can find.
#pragma once

#include "core/bible.hpp"
#include "slides/slide-style.hpp"

#include <memory>
#include <string>
#include <vector>

namespace laycue::scripture {

struct ScriptureSettings {
	std::string version;                    // file name of the chosen version ("kjv.xml")
	std::string packId;                     // the theme pack the last look came from
	int templateIndex = 0;                  // which of scriptureTemplates() is in use
	std::vector<slides::SlideStyle> styles; // one per template, with the operator's changes
	std::vector<std::string> saved;         // saved scriptures, as typed references ("John 3:16")
	std::string lastTyped;
	bool searchMode = false; // the type box search words, not references
	std::string listenUuid;  // the sound source "Listen for verses" uses; listening itself is off when OBS starts
	std::string listenName;
};

ScriptureSettings loadSettings();
void saveSettings(const ScriptureSettings &settings);

struct VersionFile {
	std::string file; // file name, unique across both folders
	std::string path; // full path
};

// The bundled versions (data/bibles) and the ones the operator added (config folder), by file name.
std::vector<VersionFile> listVersions();

// Reads and keeps a version; the same file is only read once. Null with `error` set if it can't be read.
std::shared_ptr<const Bible> loadVersion(const VersionFile &version, std::string &error);

// Checks the file is a Bible Laycue can read, then copies it into the config folder. Returns the new entry,
// or an empty one with `error` set.
VersionFile addVersion(const std::string &sourcePath, std::string &error);

} // namespace laycue::scripture

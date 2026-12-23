// The slide sets Laycue keeps: one folder of pictures each, in the plugin's own settings folder.
#pragma once

#include "core/deck.hpp"

#include <QString>

#include <string>
#include <vector>

namespace laycue::present {

QString decksFolder();

std::vector<Deck> loadDecks(); // newest first
bool saveDeck(const Deck &deck, const QString &folder);
void deleteDeck(const std::string &id);

struct SlidesSettings {
	std::string deck; // the one that was open
	int slide = 0;
};
SlidesSettings loadSettings();
void saveSettings(const SlidesSettings &settings);

} // namespace laycue::present

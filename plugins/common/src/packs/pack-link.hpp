// How Laycue's panels tell each other about looks. Each panel is its own plugin, so they talk through OBS's main
// window: choosing a pack sets a property there, and every open panel hears it. UI thread only.
#pragma once

#include "packs/theme-pack.hpp"

#include <QObject>
#include <QStringList>

#include <functional>

namespace laycue::packs {

// The parts of the pack that can change on their own: "scripture", "lyrics", "title" and "clock".
QStringList allParts();

// Dresses these parts in the pack. How they looked is remembered first, for undoPack().
void applyPack(const ThemePack &pack, const QStringList &parts = allParts());
// The same without remembering (the caller did).
void dressParts(const ThemePack &pack, const QStringList &parts);
// Remembers how these parts look, for a change a panel makes itself.
void rememberLook(const QStringList &parts);
bool canUndoPack();
void undoPack(); // back to how it was before the last change

// Calls `use` with each pack that is applied to this part from now on. Lives as long as `parent`.
void onPackApplied(QObject *parent, const char *part, std::function<void(const ThemePack &)> use);

// What a panel shows now, so "Save my look" can gather everything into one pack. `what`: "lyrics", "scripture",
// "title" or "clock"; the value is JSON.
void publishLook(const char *what, const QByteArray &json);
// Calls `heard` whenever a panel says how it looks now. Lives as long as `parent`.
void onLookPublished(QObject *parent, const char *what, std::function<void()> heard);
bool isPublished(const char *what); // whether that panel has said anything yet
// The pack made of what every panel shows now (panels that aren't installed keep the look of the last pack).
ThemePack currentLook();

} // namespace laycue::packs

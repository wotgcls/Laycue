// How Laycue's panels tell each other about looks. Each panel is its own plugin, so they talk through OBS's main
// window: choosing a pack sets a property there, and every open panel hears it. UI thread only.
#pragma once

#include "packs/theme-pack.hpp"

#include <QObject>

#include <functional>

namespace laycue::packs {

// Dresses every Laycue panel in this pack.
void applyPack(const ThemePack &pack);

// Calls `use` with each pack that is applied from now on. Lives as long as `parent`.
void onPackApplied(QObject *parent, std::function<void(const ThemePack &)> use);

// What a panel shows now, so "Save my look" can gather everything into one pack. `what`: "lyrics", "scripture",
// "title" or "clock"; the value is JSON.
void publishLook(const char *what, const QByteArray &json);
// The pack made of what every panel shows now (panels that aren't installed keep the look of the last pack).
ThemePack currentLook();

} // namespace laycue::packs

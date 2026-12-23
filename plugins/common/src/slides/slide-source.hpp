// The OBS source behind Laycue Scripture and Laycue Lyrics. Each plugin registers its own source type with
// this (its own id and name); the panel drives it through its settings. Text fades out and the next fades in,
// so verses and lines never jump.
#pragma once

#include <functional>
#include <string>

namespace laycue::slides {

// Settings keys the panel writes.
namespace key {
constexpr const char *text = "text";
constexpr const char *caption = "caption";
// ...and the style keys of slide-style-io (layout, fill, color1, color2, picture, textColor, accent, case, size)
constexpr const char *shown = "shown"; // false: fades out
// Only for the words of a split screen (kWordsId):
constexpr const char *partWidth = "part_width"; // its size: the part it fills
constexpr const char *partHeight = "part_height";
constexpr const char *idle = "idle"; // the background stays when there are no words
constexpr const char *from = "from"; // the source type the words came from
} // namespace key

// Verses and songs that fill one part of a split screen. Laycue Scenes puts this source in a layout; whatever Scripture
// or Lyrics shows goes to it as well (slide-control). Whichever of those two plugins loads first registers it.
constexpr const char *kWordsId = "laycue_words";
void registerWordsSource(const char *nameKey);

// Call once from obs_module_load. `nameKey` is the locale key for the name in OBS's Sources list.
void registerSlideSource(const char *id, const char *nameKey);

// Call after the panel is added: `bringForward` raises the panel and puts its entry control in reach, wired
// to the source's properties window, so a source in the Sources list opens the place it is driven from.
void registerSourceReveal(const char *id, const std::function<void()> &bringForward);

} // namespace laycue::slides

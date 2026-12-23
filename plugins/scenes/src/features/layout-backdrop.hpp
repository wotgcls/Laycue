// The pictures behind a layout: its background (as it is, blurred, or made from the Bible look) and the gold or silver
// frames around its parts. Laycue draws them into its own folder. UI thread.
#pragma once

#include "core/config.hpp"

#include <QImage>

#include <string>

namespace laycue {

class App;

// The Bible look as a soft background, at the given size.
QImage bibleBackdrop(int width, int height);

// Draws what `layout` asks for (backdrop, backdropPicture, sources, split) and fills in background, framePath, metal
// and bibleLook. Without a background it clears them. False if a picture could not be read or written.
bool drawLayoutPictures(Layout &layout);

// Redraws the background of every layout that takes the Bible look, if that look changed since. Quick when nothing did.
void refreshBibleBackdrops(App &app);

} // namespace laycue

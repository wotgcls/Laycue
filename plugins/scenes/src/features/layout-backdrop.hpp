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

// Puts the parts of a layout in place again. If something changed what there is room for (a logo was added, a source
// has another shape), its frames move along.
void arrangeLayout(App &app, const Layout &layout);

// Redraws what is out of date: backgrounds made from a Bible look that changed since, and frames drawn at an older size.
// Quick when nothing is.
void refreshLayoutPictures(App &app);

} // namespace laycue

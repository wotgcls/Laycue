// The "Laycue Slides" layer: one slide picture at a time, melting into the next.
#pragma once

#include <functional>
#include <string>

namespace laycue::present {

constexpr const char *kSlidesSourceId = "laycue_slides";

void registerPictureSource();
void setPanelReveal(std::function<void()> bringForward); // the button in the layer's own window

// Shows (or readies) a picture on the layer. UI thread.
bool sendPicture(const std::string &sourceName, const std::string &picture, bool shown);

} // namespace laycue::present

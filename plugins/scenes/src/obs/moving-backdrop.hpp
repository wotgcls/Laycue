// The animated background of a layout: a picture that drifts slowly, or a blurred one whose colours keep moving. An OBS
// source of Laycue's own; it is not in OBS's Add menu.
#pragma once

namespace laycue {

constexpr const char *kMovingBackdropId = "laycue_moving_backdrop";
constexpr const char *kMovingBackdropSoft = "soft"; // setting: the picture is a blurred one

void registerMovingBackdrop();

} // namespace laycue

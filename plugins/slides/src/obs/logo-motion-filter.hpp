// The movement of a service graphic, as an OBS filter on the picture Laycue made for it. While the graphic rests the
// filter does nothing at all.
#pragma once

namespace laycue::present {

constexpr const char *kLogoMotionId = "laycue_logo_motion";
constexpr const char *kLogoMotionKey = "motion"; // motion::LogoMotion

void registerLogoMotion();
void freeLogoMotion();

} // namespace laycue::present

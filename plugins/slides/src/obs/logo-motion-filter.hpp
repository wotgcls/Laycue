// The movement of a service graphic, as an OBS filter on the picture Laycue made for it. While the graphic rests the
// filter does nothing at all.
#pragma once

#include <obs-data.h>

namespace laycue::present {

constexpr const char *kLogoMotionId = "laycue_logo_motion";
constexpr const char *kLogoMotionKey = "motion";    // motion::LogoMotion
constexpr const char *kLogoMotionChosen = "chosen"; // the operator picked it

// The movement these settings ask for.
int logoMotionIn(obs_data_t *settings);

void registerLogoMotion();
void freeLogoMotion();

} // namespace laycue::present

// A window blind, very quietly: thin upright slats fold a little and open again, one just after the other, and then
// rest. Shared by the bars (living.cpp) and the logos (Names, and laycue-logo.effect in Slides). Pure C++17.
#pragma once

#include <algorithm>
#include <cmath>

namespace laycue::motion {

constexpr double kBlindsRest = 1.0;   // it has arrived before it moves
constexpr double kBlindsEvery = 13.0; // seconds, on a bar
constexpr double kBlindsTake = 11.0;
constexpr double kLogoBlindsEvery = 14.0;
constexpr double kLogoBlindsTake = 7.0;
constexpr double kBlindsLag = 0.35;  // how far the last slat is behind the first, of the whole movement
constexpr double kSlatLight = 0.085; // on a slat's lit edge when it is folded most
constexpr double kSlatShade = 0.115; // on its other edge
constexpr double kLogoFold = 0.05;   // how much narrower a folded slat of a logo looks

// How far the movement is, 0 at its start to 1 at its end; below 0 or above 1 while it rests.
inline double blindsTime(double seconds, double every, double takes)
{
	return (std::fmod(std::max(0.0, seconds), every) - kBlindsRest) / takes;
}

// How far a slat is folded, 0 open to 1. `place` is where it is, 0 at the left to 1 at the right.
inline double foldAt(double time, double place)
{
	const double t = std::clamp((time - kBlindsLag * place) / (1.0 - kBlindsLag), 0.0, 1.0);
	const double s = std::sin(3.14159265358979323846 * t);
	return s * s;
}

// The light and the shade across one slat: `across` is 0 at its left edge to 1 at its right.
inline double slatLight(double fold, double across)
{
	return kSlatLight * fold * (1.0 - across) * (1.0 - across);
}
inline double slatShade(double fold, double across)
{
	return kSlatShade * fold * across * across;
}

// How many slats a logo of w x h has.
inline int logoSlats(double w, double h)
{
	if (w <= 0 || h <= 0)
		return 1;
	return std::clamp(int(std::lround(w / (0.13 * std::min(w, h)))), 6, 24);
}

} // namespace laycue::motion

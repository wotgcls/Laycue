// How a logo moves, the same everywhere in Laycue: it rests nearly all the time, and now and then it folds and opens like
// a blind (blinds.hpp), a faint light passes over it, or it makes one turn. The numbers are saved: add new ones at the end only. Pure C++17.
#pragma once

#include <algorithm>
#include <cmath>

namespace laycue::motion {

enum class LogoMotion { Still = 0, Swipe = 1, Turn = 2, Blinds = 3, Count };

constexpr double kSwipeEvery = 14.0; // seconds
constexpr double kTurnEvery = 14.0;
constexpr double kLogoRestFirst = 1.0; // it has arrived before it moves
constexpr double kTurnSeconds = 2.0;
constexpr double kGlintSlant = 0.35;  // how far the light leans, per unit of height
constexpr double kTurnDistance = 2.2; // the eye, in logo widths
constexpr double kTurnShade = 0.4;    // darker by this much edge-on
constexpr double kPi2 = 6.283185307179586;

// Starts and stops without a jerk.
inline double smooth(double t)
{
	t = std::clamp(t, 0.0, 1.0);
	return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

// The light over a picture of w x h, `seconds` into its repeat: where its middle is at half height, or outside
// (`on` false) while it rests.
struct Glint {
	bool on = false;
	double centre = 0;
	double half = 0; // half the width of the light
};
inline Glint glintAt(double seconds, double w, double h)
{
	Glint g;
	if (w <= 0 || h <= 0)
		return g;
	const double t = (std::fmod(seconds, kSwipeEvery) - kLogoRestFirst) / std::clamp(1.8 + 0.5 * w / h, 2.2, 3.2);
	if (t <= 0.0 || t >= 1.0)
		return g;
	g.on = true;
	g.half = 0.3 * std::min(w, h);
	const double reach = g.half * 1.5 + kGlintSlant * h / 2.0; // fully outside at both ends
	g.centre = -reach + (w + 2.0 * reach) * (0.5 * t + 0.5 * smooth(t));
	return g;
}

// The light itself at `d` half widths from its middle: `light` whitens, and `shade` darkens a little on both sides, so
// it can be seen on a white logo as well. (The same sums are in laycue-logo.effect.)
inline double glintLight(double d)
{
	const double k = std::max(0.0, 1.0 - std::fabs(d));
	return 0.3 * k * k;
}
inline double glintShade(double d)
{
	return 0.1 * std::max(0.0, 1.0 - std::fabs(std::fabs(d) - 0.8) / 0.7);
}

// The angle of the turn, 0 at rest up to a whole turn. Past the edge the front shows again, so words never read
// backwards: see `facing`.
inline double turnAt(double seconds)
{
	const double t = (std::fmod(seconds, kTurnEvery) - kLogoRestFirst) / kTurnSeconds;
	return t <= 0.0 || t >= 1.0 ? 0.0 : smooth(t) * kPi2;
}
inline double facing(double angle)
{
	const double half = kPi2 / 2.0;
	return angle - half * std::round(angle / half); // -90..90 degrees
}

} // namespace laycue::motion

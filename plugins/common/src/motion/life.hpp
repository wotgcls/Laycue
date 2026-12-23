// What keeps moving on a name bar, a verse or a song while it is up. The numbers and names are saved. Pure C++17.
#pragma once

#include <algorithm>
#include <string>

namespace laycue::motion {

// Auto: the look decides. Light: a soft light runs along the accents and now and then crosses the whole bar. Glow: soft
// patches of colour drift behind the words. Sparkle: small glints come and go. Snow: flakes fall.
enum class Life { Auto = 0, Off = 1, Light = 2, Glow = 3, Sparkle = 4, Snow = 5 };
constexpr int kLifeCount = 6;

inline const char *lifeName(Life life)
{
	static const char *const names[kLifeCount] = {"auto", "off", "light", "glow", "sparkle", "snow"};
	return names[std::clamp(int(life), 0, kLifeCount - 1)];
}

inline bool lifeFromName(const std::string &name, Life &out)
{
	for (int i = 0; i < kLifeCount; ++i) {
		if (name == lifeName(Life(i))) {
			out = Life(i);
			return true;
		}
	}
	return false;
}

} // namespace laycue::motion

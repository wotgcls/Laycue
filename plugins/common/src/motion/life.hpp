// What keeps moving on a name bar, a verse or a song while it is up. The numbers and names are saved. Pure C++17.
#pragma once

#include <algorithm>
#include <string>

namespace laycue::motion {

// Auto: the look decides. Light: now and then a faint light crosses the bar. Glow: soft patches of colour drift behind
// the words. Sparkle: small glints come and go. Snow: flakes fall. Blinds: thin upright slats slowly fold and open.
enum class Life { Auto = 0, Off = 1, Light = 2, Glow = 3, Sparkle = 4, Snow = 5, Blinds = 6 };
constexpr int kLifeCount = 7;
// The order the panels offer them in, the quiet ones first.
constexpr Life kLifeOrder[kLifeCount] = {Life::Auto, Life::Off,     Life::Blinds, Life::Light,
					 Life::Glow, Life::Sparkle, Life::Snow};

inline const char *lifeName(Life life)
{
	static const char *const names[kLifeCount] = {"auto", "off", "light", "glow", "sparkle", "snow", "blinds"};
	return names[std::clamp(int(life), 0, kLifeCount - 1)];
}

// Its name in the panels: a locale key.
inline const char *lifeKey(Life life)
{
	static const char *const keys[kLifeCount] = {"Laycue.Life.Auto",  "Laycue.Life.Off",     "Laycue.Life.Light",
						     "Laycue.Life.Glow",  "Laycue.Life.Sparkle", "Laycue.Life.Snow",
						     "Laycue.Life.Blinds"};
	return keys[std::clamp(int(life), 0, kLifeCount - 1)];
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

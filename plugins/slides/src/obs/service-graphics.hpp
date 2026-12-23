// The pictures that stay up through a service: its theme, the church logo, still or moving. Each is an ordinary OBS
// picture or video source that Laycue made and marked as its own; everything about it is saved with the scene
// collection. UI thread only.
#pragma once

#include <string>
#include <vector>

namespace laycue::present {

struct Graphic {
	std::string source; // its name in the Sources list
	std::string file;
	int place = 0; // Place
	int size = 1;  // GraphicSize
	bool everywhere = false;
	bool on = false;
	bool moving = false; // a video: it has its own movement
	int motion = 0;      // motion::LogoMotion
};

std::vector<Graphic> graphics();

// Makes the source and puts it, showing, in the live scene (and in every scene when `everywhere`). Returns its name,
// or "" when OBS could not make it or there is no scene.
// A logo starts with a light that passes over it now and then; a picture for the whole screen (the service theme) starts
// still.
std::string addGraphic(const std::string &file, const std::string &name, int place, bool everywhere);

void setGraphicMotion(const std::string &source, int motion);

// True once OBS has read a moving graphic that was drawn to cover the screen.
bool coversScreen(const std::string &source);

void setGraphicOn(const std::string &source, bool on);
void placeGraphic(const std::string &source, int place, int size);
void setGraphicEverywhere(const std::string &source, bool everywhere);
void removeGraphic(const std::string &source);

// New scenes get the graphics that belong in every scene.
void refreshEverywhere();

// Moves a layer just under the lowest Laycue words (verses, songs, names, timer), so nothing covers those. With
// `underGraphics` it goes under the service graphics too.
void tuckUnderWords(const std::string &sourceName, bool underGraphics);

} // namespace laycue::present

// Where a source (a Laycue Title or Clock layer) sits: which scenes hold it, and whether the scene that is
// on Program right now shows it. UI thread only.
#pragma once

#include <obs.hpp>

#include <string>
#include <vector>

namespace laycue {

struct ScenePresence {
	std::vector<std::string> scenes; // every scene that holds the source, in scene-list order
	std::string programScene;        // the scene on Program right now
	bool inProgramScene = false;     // the Program scene holds the source
	bool shownInProgram = false;     // ...and its eye icon is on, so viewers can see it
};

ScenePresence presenceOf(const std::string &sourceName);

// Whether verses and songs fill a part of this split screen, so that their own layer (`sourceName`) stays closed in it.
bool wordsHaveAPart(obs_source_t *scene, const std::string &sourceName);

// "Show" means viewers see it: when the live scene doesn't hold the layer, it is added on top, and a closed eye icon is
// opened. With `unlessInPreview`, a layer waiting in Preview (Studio Mode) is left alone: it goes out with its scene.
void bringToLiveScene(const std::string &sourceName, bool unlessInPreview = false);

// Takes a layer off the air by closing its eye icon in the live scene. It stays in the scene, ready for next time.
void hideInLiveScene(const std::string &sourceName);

// In Studio Mode OBS puts a private copy of the scene on the air, so a change to the scene itself only shows after the
// next transition. This is that copy (null when the scene itself is on the air): change both to change what viewers see.
OBSSourceAutoRelease onAirCopy();

} // namespace laycue

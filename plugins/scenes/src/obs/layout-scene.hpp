// Builds a layout's own OBS scene: each slot's source fitted into its share of the canvas.
// Laycue only changes the scene it made; the operator's sources are shared into it, never edited.
#pragma once

#include "core/config.hpp"
#include "core/geometry.hpp"

#include <string>
#include <vector>

namespace laycue {

struct LayoutBuildResult {
	bool ok = false;
	std::string error;
	Layout layout; // with sceneUuid and sceneName filled in
};

// Makes the layout's scene if it doesn't exist (or repairs it if it does), puts each slot's
// source in place. Safe to call again at any time.
// `before` is the same layout as it was, when it is being changed: its parts that are no longer used leave the scene.
// Anything the operator added to the scene stays.
LayoutBuildResult buildLayoutScene(const Layout &layout, const Layout *before = nullptr);

// Where each part of a layout is on the canvas now. With a background, a part shown whole is exactly its picture.
std::vector<RectF> partBoxes(const Layout &layout);

// Looks what is in the top of the layout's scene (a logo, a timer) and fills in the room it needs. No room when the
// layout does not keep clear.
void measureTopRoom(Layout &layout);

// Fits every slot's source again (a camera's real size is only known once OBS has drawn it).
bool fitLayout(const Layout &layout);

// Loads a layout's background and frames again after Laycue redrew them.
void showLayoutPictures(const Layout &layout);

bool layoutSceneExists(const Layout &layout);

// Renames Laycue's scene to match a new layout name.
bool renameLayoutScene(const Layout &layout, const std::string &newName);

// Removes Laycue's scene. Never touches the operator's own sources.
bool removeLayoutScene(const Layout &layout);

} // namespace laycue

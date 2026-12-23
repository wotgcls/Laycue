// A name design in the colours of a theme. Pure logic: no libobs, no Qt.
#pragma once

#include "core/title-templates.hpp"
#include "packs/colour-theme.hpp"

namespace laycue::titles {

// Every colour keeps its job: a dark bar stays dark, a light one light, and what stood out still does.
Palette recolour(const Palette &palette, const packs::ColourTheme &theme);

} // namespace laycue::titles

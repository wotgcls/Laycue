laycue_add_plugin(
  laycue-scenes
  SOURCES
    src/plugin-main.cpp
    src/core/cue-state.cpp
    src/core/watchdog.cpp
    src/core/detect.cpp
    src/core/geometry.cpp
    src/core/autotag.cpp
    src/core/frame-style.cpp
    src/core/frame-style.hpp
    src/core/layouts.cpp
    src/core/subject-track.cpp
    src/core/subject-track.hpp
    src/core/exclusivity.cpp
    src/core/config.cpp
    src/core/scene-model.cpp
    src/core/source-kinds.cpp
    src/features/app.cpp
    src/features/auto-follow.cpp
    src/features/auto-follow.hpp
    src/features/layout-backdrop.cpp
    src/features/layout-backdrop.hpp
    src/features/layout-frame.cpp
    src/features/layout-frame.hpp
    src/features/hotkeys.cpp
    src/features/hotkeys.hpp
    src/features/overlay-engine.cpp
    src/features/profiles.cpp
    src/features/profiles.hpp
    src/features/overlay-engine.hpp
    src/store/config-io.cpp
    src/obs/scene-reader.cpp
    src/obs/scene-watcher.cpp
    src/obs/frame-grabber.cpp
    src/obs/switcher.cpp
    src/obs/pixel-reader.cpp
    src/obs/overlay-items.cpp
    src/obs/source-facts.cpp
    src/obs/source-facts.hpp
    src/obs/pushback-scene.cpp
    src/obs/layout-scene.cpp
    src/obs/moving-backdrop.cpp
    src/obs/moving-backdrop.hpp
    src/obs/subject-camera.cpp
    src/obs/subject-camera.hpp
    src/obs/scene-util.cpp
    src/obs/brand-transitions.cpp
    src/obs/brand-transitions.hpp
    src/obs/pushback-scene.hpp
    src/ui/view-takeover.cpp
    src/ui/tabs/overlays-tab.cpp
    src/ui/tabs/overlays-tab.hpp
    src/ui/labels.cpp
    src/ui/labels.hpp
    src/ui/pages/add-pushback-page.cpp
    src/ui/pages/new-layout-page.cpp
    src/ui/pages/add-pushback-page.hpp
    src/ui/pages/new-layout-page.hpp
    src/ui/pages/settings-page.cpp
    src/ui/pages/settings-page.hpp
    src/ui/pages/overlay-setup-page.cpp
    src/ui/pages/overlay-setup-page.hpp
    src/ui/view-takeover.hpp
    src/ui/laycue-dock.cpp
    src/ui/laycue-dock.hpp
    src/ui/widgets.cpp
    src/ui/widgets.hpp
    src/ui/window-preview.cpp
    src/ui/window-preview.hpp
)

# The face finder that is part of Windows. Its headers need C++20, so it is a small library of its own.
add_library(laycue-face STATIC src/obs/face-finder.cpp src/obs/face-finder.hpp)
target_include_directories(laycue-face PRIVATE src)
set_target_properties(laycue-face PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(WIN32)
  target_compile_features(laycue-face PRIVATE cxx_std_20)
  target_link_libraries(laycue-face PUBLIC windowsapp)
endif()
target_link_libraries(laycue-scenes PRIVATE laycue-face)

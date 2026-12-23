/*
Laycue Slides: a PowerPoint, the service theme and the church logo on the stream, inside OBS
Copyright (C) 2026 Laycue

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "hotkey-set.hpp"
#include "obs/logo-motion-filter.hpp"
#include "obs/picture-source.hpp"
#include "obs/service-graphics.hpp"
#include "ui/laycue-menu.hpp"
#include "ui/slides-dock.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <plugin-support.h>

#include <QMainWindow>
#include <QPointer>

#include <memory>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

namespace {

constexpr const char *kDockId = "laycue_slides";

QPointer<laycue::present::SlidesDock> g_dock; // owned by OBS's main window once added
std::unique_ptr<laycue::HotkeySet> g_hotkeys;

void frontendEvent(enum obs_frontend_event event, void *)
{
	try {
		if (event == OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED || event == OBS_FRONTEND_EVENT_FINISHED_LOADING)
			laycue::present::refreshEverywhere();
	} catch (...) {
		obs_log(LOG_ERROR, "Laycue Slides: could not refresh the service graphics");
	}
}

} // namespace

bool obs_module_load(void)
{
	laycue::present::registerPictureSource();
	laycue::present::registerLogoMotion();
	obs_log(LOG_INFO, "Laycue Slides %s loaded", PLUGIN_VERSION);
	try {
		auto *mainWindow = static_cast<QMainWindow *>(obs_frontend_get_main_window());
		auto *dock = new laycue::present::SlidesDock(mainWindow);
		if (obs_frontend_add_dock_by_id(kDockId, obs_module_text("Laycue.Present.DockTitle"), dock)) {
			g_dock = dock;
			// The source in the Sources list opens this panel: one button brings it forward.
			laycue::present::setPanelReveal([] {
				if (g_dock)
					g_dock->bringForward();
			});
			obs_frontend_add_event_callback(frontendEvent, nullptr);
			laycue::ui::addToLaycueMenu(dock, QString::fromUtf8(obs_module_text("Laycue.MenuTitle")),
						    QString::fromUtf8(obs_module_text("Laycue.Present.MenuItem")));
			g_hotkeys = std::make_unique<laycue::HotkeySet>(
				dock, "laycue_slides_hotkeys",
				std::vector<laycue::HotkeySet::Definition>{
					{"Laycue.Present.Toggle", "Laycue.Present.Hotkey.Toggle"},
					{"Laycue.Present.Next", "Laycue.Present.Hotkey.Next"},
					{"Laycue.Present.Previous", "Laycue.Present.Hotkey.Previous"},
				},
				[](int index) {
					if (g_dock)
						g_dock->runHotkey(index);
				});
		} else {
			obs_log(LOG_ERROR, "Laycue Slides: could not add the panel (id '%s' already in use?)", kDockId);
			delete dock;
		}
	} catch (...) {
		obs_log(LOG_ERROR, "Laycue Slides: the panel could not start");
	}
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(frontendEvent, nullptr);
	laycue::present::setPanelReveal(nullptr);
	g_hotkeys.reset();
	laycue::present::freeLogoMotion();
}

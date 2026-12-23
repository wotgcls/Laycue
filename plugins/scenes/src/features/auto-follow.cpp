#include "features/auto-follow.hpp"

#include "features/app.hpp"
#include "obs/scene-util.hpp"

#include <obs.hpp>

namespace laycue {

AutoFollow::AutoFollow(App &app) : app_(app)
{
	listener_ = app_.addListener([this]() { refresh(); });
}

AutoFollow::~AutoFollow()
{
	app_.removeListener(listener_);
	camera_.stop();
}

void AutoFollow::setPaused(bool paused)
{
	paused_ = paused;
	refresh();
}

void AutoFollow::handleFrontendEvent(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_EXIT:
		ready_ = false;
		camera_.stop();
		break;
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		ready_ = true;
		refresh();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		refresh();
		break;
	default:
		break;
	}
}

void AutoFollow::refresh()
{
	if (!ready_ || paused_) {
		camera_.stop();
		return;
	}
	OBSSourceAutoRelease live = obs_frontend_get_current_scene();
	OBSSourceAutoRelease preview =
		obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene() : nullptr;
	for (obs_source_t *scene : {live.Get(), preview.Get()}) { // what viewers see comes first
		const std::string uuid = str(scene ? obs_source_get_uuid(scene) : nullptr);
		for (const Layout &layout : app_.config().layouts) {
			if (uuid.empty() || layout.sceneUuid != uuid || layout.follow < 0 ||
			    layout.follow >= int(layout.sources.size()) ||
			    layout.sources[size_t(layout.follow)].uuid.empty())
				continue;
			camera_.start(uuid, layout.sources[size_t(layout.follow)].uuid);
			return;
		}
	}
	camera_.stop();
}

} // namespace laycue

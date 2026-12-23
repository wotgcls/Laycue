#include "obs/scene-presence.hpp"

#include <obs-frontend-api.h>
#include <obs.hpp>

namespace laycue {

namespace {

// Also finds a layer in a scene inside the scene ("Overlays" placed in every camera scene).
bool holds(obs_source_t *scene, obs_source_t *source, bool onlyVisible)
{
	struct Search {
		obs_source_t *source;
		bool found;
	} search = {source, false};
	const auto look = [](obs_source_t *, obs_source_t *child, void *param) {
		auto *s = static_cast<Search *>(param);
		s->found = s->found || child == s->source;
	};
	if (scene && source) {
		if (onlyVisible)
			obs_source_enum_active_tree(scene, look, &search);
		else
			obs_source_enum_full_tree(scene, look, &search);
	}
	return search.found;
}

// Opens or closes the layer's eye icon in this scene, and in scenes placed inside it that hold the layer. False if it is
// nowhere in there.
bool setEye(obs_source_t *scene, const std::string &sourceName, bool open)
{
	std::vector<OBSSource> places = {scene};
	obs_source_enum_full_tree(
		scene,
		[](obs_source_t *, obs_source_t *child, void *param) {
			if (obs_scene_from_source(child))
				static_cast<std::vector<OBSSource> *>(param)->push_back(child);
		},
		&places);
	bool found = false;
	for (const OBSSource &place : places) {
		obs_sceneitem_t *item =
			obs_scene_find_source_recursive(obs_scene_from_source(place), sourceName.c_str());
		if (!item)
			continue;
		obs_sceneitem_set_visible(item, open);
		found = true;
	}
	return found;
}

// The scene the operator sees as live, and the copy viewers see when there is one.
template<typename Do> void eachLive(const Do &doIt)
{
	OBSSourceAutoRelease live = obs_frontend_get_current_scene();
	OBSSourceAutoRelease copy = onAirCopy();
	for (obs_source_t *source : {live.Get(), copy.Get()}) {
		if (obs_scene_t *scene = source ? obs_scene_from_source(source) : nullptr)
			doIt(scene, source);
	}
}

} // namespace

OBSSourceAutoRelease onAirCopy()
{
	OBSSourceAutoRelease live = obs_frontend_get_current_scene();
	OBSSourceAutoRelease output = obs_get_output_source(0);
	if (!live || !output || !obs_frontend_preview_program_mode_active() ||
	    obs_source_get_type(output) != OBS_SOURCE_TYPE_TRANSITION)
		return OBSSourceAutoRelease(nullptr);
	OBSSourceAutoRelease shown = obs_transition_get_active_source(output);
	const char *a = shown ? obs_source_get_name(shown) : nullptr;
	const char *b = obs_source_get_name(live);
	if (!a || !b || shown.Get() == live.Get() || std::string(a) != b || !obs_scene_from_source(shown))
		return OBSSourceAutoRelease(nullptr);
	return shown;
}

bool wordsHaveAPart(obs_source_t *scene, const std::string &sourceName)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(sourceName.c_str());
	const char *id = source ? obs_source_get_unversioned_id(source) : nullptr;
	if (!scene || !id || (std::string(id) != "laycue_scripture" && std::string(id) != "laycue_lyrics"))
		return false;
	bool found = false;
	obs_source_enum_active_tree(
		scene,
		[](obs_source_t *, obs_source_t *child, void *param) {
			const char *kind = obs_source_get_unversioned_id(child);
			if (kind && std::string(kind) == "laycue_words")
				*static_cast<bool *>(param) = true;
		},
		&found);
	return found;
}

ScenePresence presenceOf(const std::string &sourceName)
{
	ScenePresence result;
	try {
		OBSSourceAutoRelease program = obs_frontend_get_current_scene();
		if (program)
			result.programScene = obs_source_get_name(program);

		struct obs_frontend_source_list scenes = {};
		obs_frontend_get_scenes(&scenes);
		for (size_t i = 0; i < scenes.sources.num; ++i) {
			obs_source_t *sceneSource = scenes.sources.array[i];
			obs_scene_t *scene = obs_scene_from_source(sceneSource);
			if (!scene)
				continue;
			const char *sceneName = obs_source_get_name(sceneSource);
			obs_sceneitem_t *item = obs_scene_find_source_recursive(scene, sourceName.c_str());
			if (!item)
				continue;
			if (sceneName)
				result.scenes.push_back(sceneName);
		}
		obs_frontend_source_list_free(&scenes);
		OBSSourceAutoRelease source = obs_get_source_by_name(sourceName.c_str());
		OBSSourceAutoRelease copy = onAirCopy();
		obs_source_t *onAir = copy ? copy.Get() : program.Get();
		const bool inPart = wordsHaveAPart(onAir, sourceName);
		result.inProgramScene = inPart || holds(onAir, source, false);
		result.shownInProgram = inPart || holds(onAir, source, true);
	} catch (...) {
	}
	return result;
}

void bringToLiveScene(const std::string &sourceName, bool unlessInPreview)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(sourceName.c_str());
	if (!source)
		return;
	bool inPart = false;
	eachLive([&](obs_scene_t *, obs_source_t *sceneSource) {
		if (!wordsHaveAPart(sceneSource, sourceName))
			return;
		inPart = true;
		setEye(sceneSource, sourceName, false); // not a second time, over the split screen
	});
	if (inPart || presenceOf(sourceName).shownInProgram)
		return;
	if (unlessInPreview && obs_frontend_preview_program_mode_active()) {
		OBSSourceAutoRelease live = obs_frontend_get_current_scene();
		OBSSourceAutoRelease preview = obs_frontend_get_current_preview_scene();
		if (preview && preview.Get() != live.Get() && holds(preview, source, true))
			return;
	}
	eachLive([&](obs_scene_t *scene, obs_source_t *sceneSource) {
		if (setEye(sceneSource, sourceName, true))
			return;
		if (obs_sceneitem_t *item = obs_scene_add(scene, source))
			obs_sceneitem_set_order(item, OBS_ORDER_MOVE_TOP);
	});
}

void hideInLiveScene(const std::string &sourceName)
{
	eachLive([&](obs_scene_t *, obs_source_t *sceneSource) { setEye(sceneSource, sourceName, false); });
}

} // namespace laycue

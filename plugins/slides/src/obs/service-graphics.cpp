#include "obs/service-graphics.hpp"

#include "core/graphic-place.hpp"
#include "motion/logo-motion.hpp"
#include "obs/logo-motion-filter.hpp"
#include "obs/scene-presence.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace laycue::present {

namespace {

constexpr const char *kMark = "laycue_graphic";
constexpr const char *kPlace = "laycue_graphic_place";
constexpr const char *kSize = "laycue_graphic_size";
constexpr const char *kEverywhere = "laycue_graphic_everywhere";
constexpr const char *kOn = "laycue_graphic_on";
constexpr const char *kMotionFilter = "Laycue logo animation";

std::string str(const char *s)
{
	return s ? std::string(s) : std::string();
}

bool isMoving(const std::string &file)
{
	const size_t dot = file.find_last_of('.');
	std::string e = dot == std::string::npos ? std::string() : file.substr(dot + 1);
	std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return e == "webm" || e == "mov" || e == "mp4" || e == "mkv";
}

bool marked(obs_source_t *source)
{
	OBSDataAutoRelease data = obs_source_get_private_settings(source);
	return data && obs_data_get_bool(data, kMark);
}

template<typename Fn> void eachScene(Fn fn)
{
	obs_frontend_source_list list = {};
	obs_frontend_get_scenes(&list);
	for (size_t i = 0; i < list.sources.num; ++i) {
		if (obs_scene_t *scene = obs_scene_from_source(list.sources.array[i]))
			fn(scene, list.sources.array[i]);
	}
	obs_frontend_source_list_free(&list);
	OBSSourceAutoRelease copy = onAirCopy(); // Studio Mode: what viewers see changes too
	if (copy)
		fn(obs_scene_from_source(copy), copy.Get());
}

// A scene used inside another scene is skipped when a graphic goes everywhere: the graphic would show twice there.
bool usedInAnotherScene(obs_source_t *sceneSource)
{
	bool used = false;
	const std::string name = str(obs_source_get_name(sceneSource));
	eachScene([&](obs_scene_t *scene, obs_source_t *source) {
		if (source != sceneSource && obs_scene_find_source_recursive(scene, name.c_str()))
			used = true;
	});
	return used;
}

void applyPlace(obs_sceneitem_t *item, int place, int size)
{
	obs_video_info ovi;
	if (!obs_get_video_info(&ovi))
		return;
	const GraphicBox box = graphicBox(place, size, ovi.base_width, ovi.base_height);
	obs_sceneitem_defer_update_begin(item);
	vec2 pos, bounds;
	vec2_set(&pos, float(box.x), float(box.y));
	vec2_set(&bounds, float(box.width), float(box.height));
	obs_sceneitem_set_alignment(item, OBS_ALIGN_TOP | OBS_ALIGN_LEFT);
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds(item, &bounds);
	uint32_t hug = OBS_ALIGN_CENTER; // a logo sits in its corner, whatever its shape
	if (place == int(Place::TopLeft))
		hug = OBS_ALIGN_TOP | OBS_ALIGN_LEFT;
	else if (place == int(Place::TopRight))
		hug = OBS_ALIGN_TOP | OBS_ALIGN_RIGHT;
	else if (place == int(Place::BottomLeft))
		hug = OBS_ALIGN_BOTTOM | OBS_ALIGN_LEFT;
	else if (place == int(Place::BottomRight))
		hug = OBS_ALIGN_BOTTOM | OBS_ALIGN_RIGHT;
	obs_sceneitem_set_bounds_alignment(item, hug);
	obs_sceneitem_defer_update_end(item);
}

bool isWords(obs_source_t *source)
{
	const std::string id = str(obs_source_get_unversioned_id(source));
	for (const char *words : {"laycue_scripture", "laycue_lyrics", "laycue_title", "laycue_clock"}) {
		if (id == words)
			return true;
	}
	return false; // not the slides, a background or the words of a split screen: a logo goes over those
}

void tuck(obs_scene_t *scene, obs_sceneitem_t *item, bool underGraphics)
{
	struct Search {
		obs_sceneitem_t *self;
		bool underGraphics;
		int index = 0;
		int target = -1;
	} search{item, underGraphics};
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *other, void *param) {
			auto *s = static_cast<Search *>(param);
			if (other == s->self)
				return true; // counted as already taken out
			obs_source_t *source = obs_sceneitem_get_source(other);
			if (s->target < 0 && source && (isWords(source) || (s->underGraphics && marked(source))))
				s->target = s->index;
			++s->index;
			return true;
		},
		&search);
	if (search.target >= 0)
		obs_sceneitem_set_order_position(item, search.target);
	else
		obs_sceneitem_set_order(item, OBS_ORDER_MOVE_TOP);
}

// A logo under a layout's moving background can't be seen: it comes up to its usual place.
void liftOverBackground(obs_scene_t *scene, const std::string &name)
{
	struct Search {
		std::string name;
		obs_sceneitem_t *item = nullptr;
		bool under = false;
	} search{name};
	obs_scene_enum_items( // bottom to top
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			auto *s = static_cast<Search *>(param);
			obs_source_t *source = obs_sceneitem_get_source(item);
			if (str(obs_source_get_name(source)) == s->name)
				s->item = item;
			else if (s->item && str(obs_source_get_unversioned_id(source)) == "laycue_moving_backdrop")
				s->under = true;
			return true;
		},
		&search);
	if (search.item && search.under)
		tuck(scene, search.item, false);
}

void putIn(obs_scene_t *scene, obs_source_t *source, const Graphic &g)
{
	if (obs_scene_find_source(scene, g.source.c_str()))
		return;
	obs_sceneitem_t *item = obs_scene_add(scene, source);
	if (!item)
		return;
	obs_sceneitem_set_visible(item, g.on);
	applyPlace(item, g.place, g.size);
	tuck(scene, item, false);
}

// The filter Laycue put on the graphic, or null.
OBSSourceAutoRelease motionFilter(obs_source_t *source)
{
	obs_source_t *found = nullptr;
	obs_source_enum_filters(
		source,
		[](obs_source_t *, obs_source_t *filter, void *param) {
			auto **out = static_cast<obs_source_t **>(param);
			if (!*out && str(obs_source_get_id(filter)) == kLogoMotionId)
				*out = obs_source_get_ref(filter);
		},
		&found);
	return OBSSourceAutoRelease(found);
}

void applyMotion(obs_source_t *source, int motion)
{
	OBSSourceAutoRelease filter = motionFilter(source);
	if (motion <= 0 || motion >= int(motion::LogoMotion::Count)) {
		if (filter)
			obs_source_filter_remove(source, filter);
		return;
	}
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_int(settings, kLogoMotionKey, motion);
	obs_data_set_bool(settings, kLogoMotionChosen, true);
	if (filter) {
		obs_source_update(filter, settings);
		return;
	}
	OBSSourceAutoRelease made = obs_source_create(kLogoMotionId, kMotionFilter, settings, nullptr);
	if (made)
		obs_source_filter_add(source, made);
}

Graphic read(obs_source_t *source)
{
	Graphic g;
	g.source = str(obs_source_get_name(source));
	OBSDataAutoRelease data = obs_source_get_private_settings(source);
	g.place = int(obs_data_get_int(data, kPlace));
	g.size = int(obs_data_get_int(data, kSize));
	g.everywhere = obs_data_get_bool(data, kEverywhere);
	g.on = obs_data_get_bool(data, kOn);
	OBSDataAutoRelease settings = obs_source_get_settings(source);
	g.file = str(obs_data_get_string(settings, "file"));
	if (g.file.empty()) {
		g.file = str(obs_data_get_string(settings, "local_file"));
		g.moving = true;
	}
	OBSSourceAutoRelease filter = motionFilter(source);
	if (filter) {
		OBSDataAutoRelease motion = obs_source_get_settings(filter);
		g.motion = logoMotionIn(motion);
	}
	return g;
}

void spread(obs_source_t *source, const Graphic &g)
{
	eachScene([&](obs_scene_t *scene, obs_source_t *sceneSource) {
		if (!usedInAnotherScene(sceneSource))
			putIn(scene, source, g);
	});
}

bool putInLive(obs_source_t *source, const Graphic &g)
{
	OBSSourceAutoRelease current = obs_frontend_get_current_scene();
	obs_scene_t *scene = current ? obs_scene_from_source(current) : nullptr;
	if (scene)
		putIn(scene, source, g);
	OBSSourceAutoRelease copy = onAirCopy();
	if (copy)
		putIn(obs_scene_from_source(copy), source, g);
	return scene != nullptr;
}

} // namespace

std::vector<Graphic> graphics()
{
	std::vector<Graphic> out;
	obs_enum_sources(
		[](void *param, obs_source_t *source) {
			if (!obs_source_removed(source) && marked(source))
				static_cast<std::vector<Graphic> *>(param)->push_back(read(source));
			return true;
		},
		&out);
	return out;
}

std::string addGraphic(const std::string &file, const std::string &name, int place, bool everywhere)
{
	std::string free = name;
	for (int n = 2;; ++n) {
		OBSSourceAutoRelease other = obs_get_source_by_name(free.c_str());
		if (!other)
			break;
		free = name + " " + std::to_string(n);
	}
	const bool moving = isMoving(file);
	OBSDataAutoRelease settings = obs_data_create();
	if (moving) {
		obs_data_set_bool(settings, "is_local_file", true);
		obs_data_set_string(settings, "local_file", file.c_str());
		obs_data_set_bool(settings, "looping", true);
		obs_data_set_bool(settings, "restart_on_activate", false); // keeps turning through scene changes
		obs_data_set_bool(settings, "clear_on_media_end", false);
	} else {
		obs_data_set_string(settings, "file", file.c_str());
	}
	OBSSourceAutoRelease source =
		obs_source_create(moving ? "ffmpeg_source" : "image_source", free.c_str(), settings, nullptr);
	if (!source)
		return std::string();
	if (moving)
		obs_source_set_muted(source, true); // a logo loop has no business in the sound
	OBSDataAutoRelease data = obs_source_get_private_settings(source);
	obs_data_set_bool(data, kMark, true);
	obs_data_set_int(data, kPlace, place);
	obs_data_set_int(data, kSize, int(GraphicSize::Medium));
	obs_data_set_bool(data, kEverywhere, everywhere);
	obs_data_set_bool(data, kOn, true);
	if (!moving && place != int(Place::FullFrame))
		applyMotion(source, int(motion::LogoMotion::Blinds));
	const Graphic g = read(source);
	if (!putInLive(source, g))
		return std::string();
	if (everywhere)
		spread(source, g);
	return free;
}

void setGraphicMotion(const std::string &name, int motion)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(name.c_str());
	if (source && marked(source))
		applyMotion(source, motion);
}

bool coversScreen(const std::string &name)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(name.c_str());
	return source && looksFullScreen(obs_source_get_width(source), obs_source_get_height(source));
}

void setGraphicOn(const std::string &name, bool on)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(name.c_str());
	if (!source || !marked(source))
		return;
	OBSDataAutoRelease data = obs_source_get_private_settings(source);
	obs_data_set_bool(data, kOn, on);
	eachScene([&](obs_scene_t *scene, obs_source_t *) {
		if (obs_sceneitem_t *item = obs_scene_find_source(scene, name.c_str()))
			obs_sceneitem_set_visible(item, on);
		if (on)
			liftOverBackground(scene, name);
	});
	if (on)
		putInLive(source, read(source)); // switching it on always shows it where you are
}

void placeGraphic(const std::string &name, int place, int size)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(name.c_str());
	if (!source || !marked(source))
		return;
	OBSDataAutoRelease data = obs_source_get_private_settings(source);
	obs_data_set_int(data, kPlace, place);
	obs_data_set_int(data, kSize, size);
	if (place == int(Place::FullFrame) && read(source).motion == int(motion::LogoMotion::Turn))
		applyMotion(source, int(motion::LogoMotion::Blinds)); // a whole screen does not turn
	eachScene([&](obs_scene_t *scene, obs_source_t *) {
		if (obs_sceneitem_t *item = obs_scene_find_source(scene, name.c_str()))
			applyPlace(item, place, size);
	});
}

void setGraphicEverywhere(const std::string &name, bool everywhere)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(name.c_str());
	if (!source || !marked(source))
		return;
	OBSDataAutoRelease data = obs_source_get_private_settings(source);
	obs_data_set_bool(data, kEverywhere, everywhere);
	const Graphic g = read(source);
	putInLive(source, g);
	if (everywhere) {
		spread(source, g);
		return;
	}
	// Back to one scene: the one on Program keeps it.
	OBSSourceAutoRelease current = obs_frontend_get_current_scene();
	eachScene([&](obs_scene_t *scene, obs_source_t *sceneSource) {
		// By name, so the copy on air in Studio Mode keeps it as well.
		const bool live = current && str(obs_source_get_name(sceneSource)) == str(obs_source_get_name(current));
		obs_sceneitem_t *item = live ? nullptr : obs_scene_find_source(scene, name.c_str());
		if (item)
			obs_sceneitem_remove(item);
	});
}

void removeGraphic(const std::string &name)
{
	OBSSourceAutoRelease source = obs_get_source_by_name(name.c_str());
	if (source && marked(source)) // only ever one Laycue made
		obs_source_remove(source);
}

void refreshEverywhere()
{
	for (const Graphic &g : graphics()) {
		if (!g.everywhere)
			continue;
		OBSSourceAutoRelease source = obs_get_source_by_name(g.source.c_str());
		if (source)
			spread(source, g);
	}
}

void tuckUnderWords(const std::string &sourceName, bool underGraphics)
{
	OBSSourceAutoRelease current = obs_frontend_get_current_scene();
	OBSSourceAutoRelease copy = onAirCopy();
	for (obs_source_t *source : {current.Get(), copy.Get()}) {
		obs_scene_t *scene = source ? obs_scene_from_source(source) : nullptr;
		obs_sceneitem_t *item = scene ? obs_scene_find_source(scene, sourceName.c_str()) : nullptr;
		if (item)
			tuck(scene, item, underGraphics);
	}
}

} // namespace laycue::present

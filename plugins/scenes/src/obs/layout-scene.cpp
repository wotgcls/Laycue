#include "obs/layout-scene.hpp"

#include "core/frame-style.hpp"
#include "core/geometry.hpp"
#include "core/layouts.hpp"
#include "obs/moving-backdrop.hpp"
#include "obs/overlay-items.hpp"
#include "obs/scene-util.hpp"
#include "packs/pack-link.hpp"
#include "slides/slide-control.hpp"
#include "slides/slide-source.hpp"

#include <obs-frontend-api.h>
#include <obs.hpp>
#include <plugin-support.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace laycue {

namespace {

constexpr const char *kPrefix = "Laycue · ";

// The layout's scene, or null. The returned reference is released by the caller (RAII).
OBSSourceAutoRelease openScene(const Layout &layout)
{
	OBSSourceAutoRelease scene = obs_get_source_by_uuid(layout.sceneUuid.c_str());
	if (!scene && !layout.sceneName.empty())
		scene = obs_get_source_by_name(layout.sceneName.c_str());
	if (scene && !obs_scene_from_source(scene))
		return OBSSourceAutoRelease(nullptr);
	return scene;
}

bool isSlotSource(const Layout &layout, const std::string &uuid)
{
	return !uuid.empty() && std::any_of(layout.sources.begin(), layout.sources.end(),
					    [&](const SlotSource &slot) { return slot.uuid == uuid; });
}

// Words that have a part to themselves, instead of lying over a slide or a camera.
bool isWordsSlot(const Layout &layout, size_t slot)
{
	return !layout.wordsUuid.empty() && slot < layout.sources.size() &&
	       layout.sources[slot].uuid == layout.wordsUuid;
}

bool isOwn(const Layout &layout, const std::string &uuid)
{
	return isSlotSource(layout, uuid) || (!uuid.empty() && (uuid == layout.backgroundUuid ||
								uuid == layout.frameUuid || uuid == layout.wordsUuid));
}

// Every item of the scene, bottom to top.
std::vector<obs_sceneitem_t *> itemsOf(obs_scene_t *scene)
{
	std::vector<obs_sceneitem_t *> items;
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			static_cast<std::vector<obs_sceneitem_t *> *>(param)->push_back(item);
			return true;
		},
		&items);
	return items;
}

std::string uuidOf(obs_sceneitem_t *item)
{
	obs_source_t *source = obs_sceneitem_get_source(item);
	return str(source ? obs_source_get_uuid(source) : nullptr);
}

// What the operator put behind the parts by hand: it stays behind them.
std::vector<obs_sceneitem_t *> extrasBehind(obs_scene_t *scene, const Layout &layout)
{
	std::vector<obs_sceneitem_t *> behind;
	for (obs_sceneitem_t *item : itemsOf(scene)) {
		const std::string uuid = uuidOf(item);
		if (isSlotSource(layout, uuid))
			return behind;
		if (!isOwn(layout, uuid))
			behind.push_back(item);
	}
	return {}; // no part is in the scene yet: nothing is behind one
}

// The settings of a picture source; the animated background also needs to know whether its picture is a blurred one.
OBSDataAutoRelease pictureSettings(const std::string &file, bool soft)
{
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "file", file.c_str());
	obs_data_set_bool(settings, kMovingBackdropSoft, soft);
	return settings;
}

// An image source in the scene showing `file` (made if it isn't there yet, so a rebuild finds the same one).
// Returns its UUID, or "" if OBS couldn't make it.
std::string ensureImage(obs_scene_t *scene, const std::string &uuid, const std::string &name, const std::string &file,
			bool moving = false, bool soft = false)
{
	const char *kind = moving ? kMovingBackdropId : "image_source";
	OBSDataAutoRelease settings = pictureSettings(file, soft);
	OBSSourceAutoRelease source = uuid.empty() ? nullptr : obs_get_source_by_uuid(uuid.c_str());
	if (source && str(obs_source_get_unversioned_id(source)) != kind)
		source = nullptr; // still before, animated now, or the other way round: a new one takes its place
	if (source)
		obs_source_update(source, settings);
	else
		source = obs_source_create(kind, freeSourceName(name).c_str(), settings, nullptr);
	if (!source)
		return std::string();
	const std::string id = str(obs_source_get_uuid(source));
	if (!itemForSource(scene, id) && !obs_scene_add(scene, source))
		return std::string();
	return id;
}

// The source for verses and songs in one part. Empty if the Bible and Songs plugins aren't installed.
std::string ensureWords(obs_scene_t *scene, const Layout &layout)
{
	OBSSourceAutoRelease source = layout.wordsUuid.empty() ? nullptr
							       : obs_get_source_by_uuid(layout.wordsUuid.c_str());
	if (!source) {
		if (!obs_source_get_display_name(slides::kWordsId))
			return std::string();
		source = obs_source_create(slides::kWordsId, freeSourceName("Laycue words · " + layout.name).c_str(),
					   nullptr, nullptr);
		slides::fillPart(source, packs::currentLook().scripture);
	}
	const std::string id = str(source ? obs_source_get_uuid(source) : nullptr);
	if (id.empty() || (!itemForSource(scene, id) && !obs_scene_add(scene, source)))
		return std::string();
	return id;
}

// While words fill a part, their own layers stay closed in this scene, and open again when they don't.
void setWordLayers(obs_scene_t *scene, bool open)
{
	for (obs_sceneitem_t *item : itemsOf(scene)) {
		const char *kind = obs_source_get_unversioned_id(obs_sceneitem_get_source(item));
		if (kind && (str(kind) == "laycue_scripture" || str(kind) == "laycue_lyrics"))
			obs_sceneitem_set_visible(item, open);
	}
}

// Puts a picture item over the whole canvas at the bottom of the stack.
void placeFullCanvas(obs_scene_t *scene, const std::string &uuid, const Canvas &canvas, bool cover)
{
	obs_sceneitem_t *item = uuid.empty() ? nullptr : itemForSource(scene, uuid);
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.c_str());
	if (!item || !source)
		return;
	const RectF whole{0, 0, canvas.w, canvas.h};
	double w = 0, h = 0;
	sourceSize(source, canvas, w, h);
	const Placement placement = cover ? fillWindow(w, h, whole) : Placement{whole, Crop{}};
	placeItem(item, placement.box, placement.crop);
	obs_sceneitem_set_visible(item, true);
	obs_sceneitem_set_order(item, OBS_ORDER_MOVE_BOTTOM);
}

} // namespace

std::vector<RectF> partBoxes(const Layout &layout)
{
	const LayoutTemplate *shape = findTemplate(layout.templateId);
	if (!shape)
		return {};
	const Canvas canvas = readCanvas();
	const LayoutTemplate adjusted = withSplit(*shape, layout.split);
	if (layout.backdrop != Backdrop::Bible && layout.backdropPicture.empty())
		return slotRects(adjusted, canvas.w, canvas.h, 0);
	std::vector<PartSize> sizes;
	for (size_t i = 0; i < layout.sources.size(); ++i) {
		PartSize size{canvas.w, canvas.h,
			      layout.fit == FitMode::Whole && int(i) != layout.follow && !isWordsSlot(layout, i)};
		OBSSourceAutoRelease source = obs_get_source_by_uuid(layout.sources[i].uuid.c_str());
		if (source)
			sourceSize(source, canvas, size.w, size.h);
		sizes.push_back(size);
	}
	const Room room = layout.keepClear ? Room{layout.topRoom, layout.words >= 0 ? 0 : canvas.h * kWordsRoom,
						  layout.topFrom, layout.topTo}
					   : Room{};
	return arrangeParts(adjusted, canvas.w, canvas.h, frameGap(canvas.w, canvas.h), room, sizes);
}

void measureTopRoom(Layout &layout)
{
	layout.topRoom = layout.topFrom = layout.topTo = 0;
	if (!layout.keepClear)
		return;
	const Canvas canvas = readCanvas();
	std::vector<RectF> spots;
	for (const OverlayItem &item : readSceneItems(layout.sceneUuid)) {
		// Words come and go, and have the room at the bottom.
		if (!item.visible || isOwn(layout, item.sourceUuid) || item.typeId == "laycue_title" ||
		    item.typeId == "laycue_scripture" || item.typeId == "laycue_lyrics")
			continue;
		const bool big = item.box.area() > canvas.w * canvas.h * 0.4; // a full overlay, mostly see-through
		spots.push_back(big ? measureSpot(item.sceneUuid, item.itemId) : item.box);
	}
	const Room room = topRoomFor(spots, canvas.h, frameGap(canvas.w, canvas.h));
	layout.topRoom = room.top;
	layout.topFrom = room.topFrom;
	layout.topTo = room.topTo;
}

bool fitLayout(const Layout &layout)
{
	OBSSourceAutoRelease sceneSource = openScene(layout);
	const LayoutTemplate *shape = findTemplate(layout.templateId);
	if (!sceneSource || !shape)
		return false;
	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	const std::string ownUuid = str(obs_source_get_uuid(sceneSource));
	const std::vector<obs_sceneitem_t *> behind = extrasBehind(scene, layout);
	const Canvas canvas = readCanvas();
	const bool framed = !layout.background.empty();
	const std::vector<RectF> rects = partBoxes(layout);

	// Verses and songs lie over their part, see-through until they show.
	OBSSourceAutoRelease words = layout.words < 0 ? nullptr : obs_get_source_by_uuid(layout.wordsUuid.c_str());
	if (words && size_t(layout.words) < rects.size()) {
		const RectF &part = rects[size_t(layout.words)];
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_int(settings, slides::key::partWidth, std::lround(part.w));
		obs_data_set_int(settings, slides::key::partHeight, std::lround(part.h));
		obs_data_set_bool(settings, slides::key::idle, isWordsSlot(layout, size_t(layout.words)));
		obs_source_update(words, settings);
		if (obs_sceneitem_t *item = itemForSource(scene, layout.wordsUuid)) {
			placeItem(item, part, Crop{});
			obs_sceneitem_set_visible(item, true);
			obs_sceneitem_set_order(item, OBS_ORDER_MOVE_BOTTOM); // the parts go under it next
		}
	}

	// Slots are stacked in order, so a later slot (the small picture) sits above an earlier one. They go to the bottom,
	// last one first: a logo, a song or a verse in this scene stays on top of them.
	for (size_t i = std::min(rects.size(), layout.sources.size()); i-- > 0;) {
		const SlotSource &slot = layout.sources[i];
		if (slot.uuid.empty() || slot.uuid == ownUuid)
			continue; // an empty slot, or a scene that would contain itself
		OBSSourceAutoRelease source = obs_get_source_by_uuid(slot.uuid.c_str());
		if (!source)
			continue;
		obs_sceneitem_t *item = itemForSource(scene, slot.uuid);
		if (!item)
			item = obs_scene_add(scene, source);
		if (!item)
			continue;
		double w = 0, h = 0;
		sourceSize(source, canvas, w, h);
		// A followed camera always fills its part, and keeps the frame it has moved to.
		const bool follows = int(i) == layout.follow;
		Placement placement = layout.fit == FitMode::Whole && !follows ? fitInsideWindow(w, h, rects[i])
									       : fillWindow(w, h, rects[i]);
		if (follows) {
			obs_sceneitem_crop now;
			obs_sceneitem_get_crop(item, &now);
			const int total = placement.crop.left + placement.crop.right;
			if (now.left + now.right > 0 && std::abs(now.left + now.right - total) <= 2) {
				placement.crop.left = std::min(now.left, total);
				placement.crop.right = total - placement.crop.left;
			}
		}
		if (isWordsSlot(layout, i))
			placement = {rects[i], Crop{}}; // it is drawn at the size of its part
		placeItem(item, placement.box, placement.crop);
		obs_sceneitem_set_visible(item, true);
		obs_sceneitem_set_order(item, OBS_ORDER_MOVE_BOTTOM);
	}

	if (framed) {
		// Bottom of the stack, back to front: the background picture, then the frames, then the slots above.
		placeFullCanvas(scene, layout.frameUuid, canvas, false);
		placeFullCanvas(scene, layout.backgroundUuid, canvas, true);
	}

	for (size_t i = behind.size(); i-- > 0;)
		obs_sceneitem_set_order(behind[i], OBS_ORDER_MOVE_BOTTOM);
	return true;
}

LayoutBuildResult buildLayoutScene(const Layout &input, const Layout *before)
{
	LayoutBuildResult result;
	result.layout = input;
	Layout &layout = result.layout;

	if (!findTemplate(layout.templateId)) {
		result.error = "Laycue doesn't know this layout shape.";
		return result;
	}

	OBSSourceAutoRelease sceneSource = openScene(layout);
	if (!sceneSource) {
		const std::string name = freeSourceName(std::string(kPrefix) + layout.name);
		obs_scene_t *created = obs_scene_create(name.c_str());
		if (!created) {
			result.error = "OBS couldn't make a scene for this layout.";
			return result;
		}
		sceneSource = OBSSourceAutoRelease(obs_source_get_ref(obs_scene_get_source(created)));
		obs_scene_release(created);
	}
	layout.sceneUuid = str(obs_source_get_uuid(sceneSource));
	layout.sceneName = str(obs_source_get_name(sceneSource));

	obs_scene_t *scene = obs_scene_from_source(sceneSource);
	if (scene && !layout.background.empty()) {
		layout.backgroundUuid = ensureImage(scene, layout.backgroundUuid, "Laycue background · " + layout.name,
						    layout.background, layout.animated,
						    layout.backdrop != Backdrop::Picture);
		layout.frameUuid = layout.framePath.empty()
					   ? std::string()
					   : ensureImage(scene, layout.frameUuid, "Laycue frames · " + layout.name,
							 layout.framePath);
	}

	if (scene && layout.words >= 0) {
		layout.wordsUuid = ensureWords(scene, layout);
		if (layout.wordsUuid.empty())
			layout.words = -1;
	}
	if (scene && (layout.words >= 0 || (before && before->words >= 0)))
		setWordLayers(scene, layout.words < 0);

	// Only what Laycue itself put there for the layout before this change goes; the rest is the operator's.
	if (scene && before) {
		for (obs_sceneitem_t *item : itemsOf(scene)) {
			const std::string uuid = uuidOf(item);
			if (isOwn(*before, uuid) && !isOwn(layout, uuid))
				obs_sceneitem_remove(item);
		}
	}

	result.ok = fitLayout(layout);
	if (!result.ok)
		result.error = "OBS couldn't set up the layout scene.";
	return result;
}

void showLayoutPictures(const Layout &layout)
{
	// The same source everywhere, so the picture on the air changes too.
	for (const auto &[uuid, file] :
	     {std::pair(layout.backgroundUuid, layout.background), std::pair(layout.frameUuid, layout.framePath)}) {
		OBSSourceAutoRelease source = uuid.empty() ? nullptr : obs_get_source_by_uuid(uuid.c_str());
		if (!source)
			continue;
		OBSDataAutoRelease settings = pictureSettings(file, layout.backdrop != Backdrop::Picture);
		obs_source_update(source, settings);
	}
}

bool layoutSceneExists(const Layout &layout)
{
	OBSSourceAutoRelease sceneSource = openScene(layout);
	return sceneSource != nullptr;
}

bool renameLayoutScene(const Layout &layout, const std::string &newName)
{
	OBSSourceAutoRelease sceneSource = openScene(layout);
	if (!sceneSource || str(obs_source_get_name(sceneSource)).rfind(kPrefix, 0) != 0)
		return false;
	const std::string wanted = std::string(kPrefix) + newName;
	if (str(obs_source_get_name(sceneSource)) == wanted)
		return true;
	obs_source_set_name(sceneSource, freeSourceName(wanted).c_str());
	return true;
}

bool removeLayoutScene(const Layout &layout)
{
	OBSSourceAutoRelease sceneSource = openScene(layout);
	if (!sceneSource)
		return false;
	// Only ever a scene Laycue made: its name starts with "Laycue · ".
	if (str(obs_source_get_name(sceneSource)).rfind(kPrefix, 0) != 0)
		return false;
	obs_source_remove(sceneSource);
	return true;
}

} // namespace laycue

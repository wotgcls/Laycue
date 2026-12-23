#include "obs/subject-camera.hpp"

#include "obs/face-finder.hpp"
#include "obs/scene-util.hpp"

#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace laycue {

namespace {

constexpr uint32_t kW = 640, kH = 360; // big enough for a face, small enough to cost nothing
constexpr double kEvery = 0.125;       // seconds between looks

struct GraphicsGuard {
	GraphicsGuard() { obs_enter_graphics(); }
	~GraphicsGuard() { obs_leave_graphics(); }
	GraphicsGuard(const GraphicsGuard &) = delete;
	GraphicsGuard &operator=(const GraphicsGuard &) = delete;
};

// The camera's item, and how much of its width the part of the layout has room for (source pixels).
struct Frame {
	obs_sceneitem_t *item = nullptr;
	int left = 0;
	double shown = 0;
};

Frame frameIn(obs_source_t *sceneSource, const std::string &cameraUuid, double w, double h)
{
	Frame frame;
	obs_scene_t *scene = sceneSource ? obs_scene_from_source(sceneSource) : nullptr;
	obs_sceneitem_t *item = scene ? itemForSource(scene, cameraUuid) : nullptr;
	if (!item || obs_sceneitem_get_bounds_type(item) != OBS_BOUNDS_STRETCH)
		return frame;
	vec2 bounds;
	obs_sceneitem_get_bounds(item, &bounds);
	if (bounds.x < 1 || bounds.y < 1)
		return frame;
	obs_sceneitem_crop crop;
	obs_sceneitem_get_crop(item, &crop);
	frame.shown = h * double(bounds.x) / double(bounds.y);
	if (frame.shown > w * 0.95)
		return frame; // there is nothing to slide
	frame.item = item;
	frame.left = crop.left;
	return frame;
}

void slide(const Frame &frame, double w, double center)
{
	const int shown = int(std::lround(frame.shown));
	obs_sceneitem_crop now, want = {};
	obs_sceneitem_get_crop(frame.item, &now);
	want.left = cropLeft(center, w, shown);
	want.right = std::max(0, int(w) - want.left - shown);
	if (now.left != want.left || now.right != want.right || now.top != 0 || now.bottom != 0)
		obs_sceneitem_set_crop(frame.item, &want);
}

} // namespace

SubjectCamera::~SubjectCamera()
{
	stop();
}

void SubjectCamera::start(const std::string &sceneUuid, const std::string &cameraUuid)
{
	if (running_ && sceneUuid == sceneUuid_ && cameraUuid == cameraUuid_)
		return;
	stop();
	OBSSourceAutoRelease scene = obs_get_source_by_uuid(sceneUuid.c_str());
	OBSSourceAutoRelease camera = obs_get_source_by_uuid(cameraUuid.c_str());
	if (!scene || !camera)
		return;
	sceneUuid_ = sceneUuid;
	cameraUuid_ = cameraUuid;
	scene_ = obs_source_get_weak_source(scene);
	camera_ = obs_source_get_weak_source(camera);
	placed_ = false;
	sinceLook_ = 1;
	drawn_ = false;
	known_ = false;
	picture_.clear();
	started_ = false;
	quit_ = false;
	worker_ = std::thread([this]() { work(); });
	running_ = true;
	obs_add_tick_callback(tickCallback, this);
}

void SubjectCamera::stop()
{
	if (!running_)
		return;
	running_ = false;
	obs_remove_tick_callback(tickCallback, this); // returns once no tick is running
	{
		std::lock_guard<std::mutex> lock(mutex_);
		quit_ = true;
	}
	wake_.notify_all();
	if (worker_.joinable())
		worker_.join();
	GraphicsGuard graphics;
	if (texture_)
		gs_texrender_destroy(texture_);
	if (stage_)
		gs_stagesurface_destroy(stage_);
	texture_ = nullptr;
	stage_ = nullptr;
}

void SubjectCamera::tickCallback(void *param, float seconds)
{
	try {
		static_cast<SubjectCamera *>(param)->tick(double(seconds));
	} catch (...) {
		obs_log(LOG_ERROR, "Following the speaker: a frame failed");
	}
}

void SubjectCamera::tick(double seconds)
{
	OBSSourceAutoRelease scene = obs_weak_source_get_source(scene_);
	OBSSourceAutoRelease camera = obs_weak_source_get_source(camera_);
	if (!scene || !camera)
		return;
	const double w = obs_source_get_width(camera), h = obs_source_get_height(camera);
	if (w < 16 || h < 16)
		return; // the camera hasn't started yet
	const Frame frame = frameIn(scene, cameraUuid_, w, h);
	if (!frame.item)
		return;

	if (!placed_) { // begin from the frame viewers already see
		placed_ = true;
		path_.reset((frame.left + frame.shown / 2) / w);
		target_ = path_.center();
		std::lock_guard<std::mutex> lock(mutex_);
		start_ = path_.center();
		started_ = true;
	}
	if (known_)
		path_.step(target_, frame.shown / w, seconds);
	slide(frame, w, path_.center());

	// In studio mode OBS puts a copy of the scene on the stream: the copy follows too.
	OBSSourceAutoRelease output = obs_get_output_source(0);
	if (output && obs_source_get_type(output) == OBS_SOURCE_TYPE_TRANSITION) {
		for (const obs_transition_target side : {OBS_TRANSITION_SOURCE_A, OBS_TRANSITION_SOURCE_B}) {
			OBSSourceAutoRelease copy = obs_transition_get_source(output, side);
			if (!copy || copy == scene || str(obs_source_get_name(copy)) != str(obs_source_get_name(scene)))
				continue;
			const Frame live = frameIn(copy, cameraUuid_, w, h);
			if (live.item)
				slide(live, w, path_.center());
		}
	}

	sinceLook_ += seconds;
	if (drawn_ && ++waited_ >= 2) {
		GraphicsGuard graphics;
		collect();
	}
	if (!drawn_ && sinceLook_ >= kEvery) {
		sinceLook_ = 0;
		GraphicsGuard graphics;
		look(camera);
	}
}

void SubjectCamera::look(obs_source_t *camera)
{
	if (!texture_)
		texture_ = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!stage_)
		stage_ = gs_stagesurface_create(kW, kH, GS_RGBA);
	if (!texture_ || !stage_)
		return;
	gs_texrender_reset(texture_);
	if (!gs_texrender_begin(texture_, kW, kH))
		return;
	vec4 black;
	vec4_set(&black, 0, 0, 0, 1);
	gs_clear(GS_CLEAR_COLOR, &black, 0, 0);
	gs_ortho(0, float(obs_source_get_width(camera)), 0, float(obs_source_get_height(camera)), -100, 100);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	obs_source_video_render(camera);
	gs_blend_state_pop();
	gs_texrender_end(texture_);
	gs_stage_texture(stage_, gs_texrender_get_texture(texture_));
	drawn_ = true;
	waited_ = 0;
}

// Two frames after it was drawn, the copy is ready and reading it does not hold up OBS.
void SubjectCamera::collect()
{
	drawn_ = false;
	uint8_t *data = nullptr;
	uint32_t line = 0;
	if (!gs_stagesurface_map(stage_, &data, &line))
		return;
	std::vector<uint8_t> grey;
	if (data) {
		grey.resize(size_t(kW) * kH);
		for (uint32_t y = 0; y < kH; ++y) {
			const uint8_t *p = data + size_t(line) * y;
			for (uint32_t x = 0; x < kW; ++x, p += 4)
				grey[size_t(y) * kW + x] = uint8_t((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
		}
	}
	gs_stagesurface_unmap(stage_);
	if (grey.empty())
		return;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		picture_ = std::move(grey); // an older one the worker had no time for is dropped
	}
	wake_.notify_one();
}

void SubjectCamera::work()
{
	try {
		std::unique_ptr<FaceFinder> faces = FaceFinder::make();
		SubjectFinder finder;
		bool ready = false;
		int count = 0;
		for (;;) {
			std::vector<uint8_t> picture;
			{
				std::unique_lock<std::mutex> lock(mutex_);
				wake_.wait(lock, [this]() { return quit_ || (started_ && !picture_.empty()); });
				if (quit_)
					return;
				picture.swap(picture_);
				if (!ready) {
					finder.reset(start_);
					ready = true;
				}
			}
			finder.feed(picture, int(kW), int(kH));
			double x = 0;
			if (faces && count++ % 3 == 0 && faces->find(picture, int(kW), int(kH), finder.x(), x))
				finder.sawFace(x);
			if (finder.sure()) {
				target_ = finder.x();
				known_ = true;
			}
		}
	} catch (...) {
		obs_log(LOG_ERROR, "Following the speaker stopped: the frame stays where it is");
	}
}

} // namespace laycue

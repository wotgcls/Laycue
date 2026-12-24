#include "obs/logo-motion-filter.hpp"

#include "motion/blinds.hpp"
#include "motion/logo-motion.hpp"

#include <graphics/vec2.h>
#include <obs-module.h>
#include <plugin-support.h>

#include <atomic>
#include <cmath>

namespace laycue::present {

namespace {

using motion::LogoMotion;

struct Filter {
	obs_source_t *source = nullptr;
	std::atomic<int> motion{0};
	std::atomic<double> seconds{0.0};
};

gs_effect_t *g_effect = nullptr;
bool g_tried = false;

// Graphics thread.
gs_effect_t *effect()
{
	if (!g_tried) {
		g_tried = true;
		char *path = obs_module_file("effects/laycue-logo.effect");
		if (path)
			g_effect = gs_effect_create_from_file(path, nullptr);
		bfree(path);
		if (!g_effect)
			obs_log(LOG_ERROR, "Laycue Slides: the logo animation could not be loaded; logos stay still");
	}
	return g_effect;
}

void update(void *data, obs_data_t *settings)
{
	auto *f = static_cast<Filter *>(data);
	f->motion = logoMotionIn(settings);
	f->seconds = 0.0; // it moves a second after it was chosen, so the choice can be seen
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *f = new Filter();
	f->source = source;
	update(f, settings);
	return f;
}

void destroy(void *data)
{
	delete static_cast<Filter *>(data);
}

void tick(void *data, float seconds)
{
	auto *f = static_cast<Filter *>(data);
	const int kind = f->motion;
	const double every = kind == int(LogoMotion::Blinds) ? motion::kLogoBlindsEvery
			     : kind == int(LogoMotion::Turn) ? motion::kTurnEvery
							     : motion::kSwipeEvery;
	f->seconds = std::fmod(f->seconds + seconds, every);
}

void setFloat(gs_effect_t *e, const char *name, double value)
{
	gs_effect_set_float(gs_effect_get_param_by_name(e, name), float(value));
}

void render(void *data, gs_effect_t *)
{
	auto *f = static_cast<Filter *>(data);
	obs_source_t *target = obs_filter_get_target(f->source);
	const double w = target ? obs_source_get_base_width(target) : 0;
	const double h = target ? obs_source_get_base_height(target) : 0;
	motion::Glint glint;
	double angle = 0.0;
	double blinds = -1.0; // at rest
	if (f->motion == int(LogoMotion::Swipe))
		glint = motion::glintAt(f->seconds, w, h);
	else if (f->motion == int(LogoMotion::Turn) && w > 0 && h > 0)
		angle = motion::facing(motion::turnAt(f->seconds));
	else if (f->motion == int(LogoMotion::Blinds))
		blinds = motion::blindsTime(f->seconds, motion::kLogoBlindsEvery, motion::kLogoBlindsTake);
	const bool folds = blinds > 0.0 && blinds < 1.0;
	const bool moves = glint.on || folds || std::fabs(angle) > 1e-4;
	gs_effect_t *e = moves ? effect() : nullptr;
	if (!e || !obs_source_process_filter_begin(f->source, GS_RGBA, OBS_ALLOW_DIRECT_RENDERING)) {
		if (!moves || !e)
			obs_source_skip_video_filter(f->source);
		return;
	}
	setFloat(e, "aspect", h / w);
	setFloat(e, "centre", glint.centre / w);
	setFloat(e, "halfWidth", glint.on ? glint.half / w : 0.0);
	setFloat(e, "slant", motion::kGlintSlant);
	setFloat(e, "cosine", std::cos(angle));
	setFloat(e, "sine", std::sin(angle));
	setFloat(e, "distanceToEye", motion::kTurnDistance);
	setFloat(e, "shadeEdgeOn", motion::kTurnShade);
	setFloat(e, "slats", motion::logoSlats(w, h));
	setFloat(e, "blindsTime", folds ? blinds : 0.0);
	setFloat(e, "blindsLag", motion::kBlindsLag);
	setFloat(e, "slatLight", motion::kSlatLight);
	setFloat(e, "slatShade", motion::kSlatShade);
	setFloat(e, "slatFold", motion::kLogoFold);
	vec2 pixels;
	vec2_set(&pixels, float(w), float(h));
	gs_effect_set_vec2(gs_effect_get_param_by_name(e, "pixels"), &pixels);
	obs_source_process_filter_end(f->source, e, 0, 0);
}

const char *displayName(void *)
{
	return obs_module_text("Laycue.Present.LogoMotion");
}

} // namespace

int logoMotionIn(obs_data_t *settings)
{
	const int motion = int(obs_data_get_int(settings, kLogoMotionKey));
	// Every logo used to be given the light by itself. One that was not chosen by hand since then folds instead.
	if (motion == int(LogoMotion::Swipe) && !obs_data_get_bool(settings, kLogoMotionChosen))
		return int(LogoMotion::Blinds);
	return motion;
}

void registerLogoMotion()
{
	obs_source_info info = {};
	info.id = kLogoMotionId;
	info.type = OBS_SOURCE_TYPE_FILTER;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CAP_DISABLED; // chosen in Laycue's panel, not in OBS's list
	info.get_name = displayName;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.video_tick = tick;
	info.video_render = render;
	obs_register_source(&info);
}

void freeLogoMotion()
{
	if (!g_effect)
		return;
	obs_enter_graphics();
	gs_effect_destroy(g_effect);
	obs_leave_graphics();
	g_effect = nullptr;
}

} // namespace laycue::present

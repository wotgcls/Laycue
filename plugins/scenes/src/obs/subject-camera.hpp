// Keeps a speaker in view in one part of a layout: looks at the camera a few times a second (a small copy, on a thread
// of its own) and slides the crop of the camera's scene item a little every frame. Only the crop in Laycue's own layout
// scene changes; the camera and every other scene are left alone.
#pragma once

#include "core/subject-track.hpp"

#include <obs.hpp>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct gs_texture_render;
struct gs_stage_surface;

namespace laycue {

class SubjectCamera {
public:
	SubjectCamera() = default;
	~SubjectCamera();

	SubjectCamera(const SubjectCamera &) = delete;
	SubjectCamera &operator=(const SubjectCamera &) = delete;

	// UI thread. Starting what is already being followed changes nothing.
	void start(const std::string &sceneUuid, const std::string &cameraUuid);
	void stop(); // the frame stays where it is

private:
	static void tickCallback(void *param, float seconds);
	void tick(double seconds);
	void look(obs_source_t *camera); // graphics thread: draws the small copy
	void collect();                  // graphics thread: reads the copy drawn a frame ago
	void work();                     // the thread that finds the speaker

	std::string sceneUuid_, cameraUuid_;
	bool running_ = false; // UI thread
	OBSWeakSourceAutoRelease scene_, camera_;

	// graphics thread
	FramePath path_;
	bool placed_ = false;
	double sinceLook_ = 1;
	int waited_ = 0;
	bool drawn_ = false;
	gs_texture_render *texture_ = nullptr;
	gs_stage_surface *stage_ = nullptr;

	std::atomic<double> target_{0.5};
	std::atomic<bool> known_{false}; // the speaker has been found at least once

	std::thread worker_;
	std::mutex mutex_;
	std::condition_variable wake_;
	std::vector<uint8_t> picture_; // waiting for the worker; empty when it has it
	double start_ = 0.5;
	bool started_ = false;
	bool quit_ = false;
};

} // namespace laycue

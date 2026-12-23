// Decides when the speaker is followed: while a layout that asks for it is live, or waiting in Preview so it is right
// before it goes live. Can be paused for the moment without changing the layout. UI thread only.
#pragma once

#include "obs/subject-camera.hpp"

#include <obs-frontend-api.h>

namespace laycue {

class App;
struct Layout;

class AutoFollow {
public:
	explicit AutoFollow(App &app);
	~AutoFollow();

	AutoFollow(const AutoFollow &) = delete;
	AutoFollow &operator=(const AutoFollow &) = delete;

	void handleFrontendEvent(enum obs_frontend_event event);
	void setPaused(bool paused);
	bool paused() const { return paused_; }

private:
	void refresh();

	App &app_;
	SubjectCamera camera_;
	int listener_ = 0;
	bool paused_ = false;
	bool ready_ = false;
};

} // namespace laycue

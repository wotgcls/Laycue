// Listens to one OBS sound source and suggests the Bible verses the speaker names. It copies that source's sound to
// the laycue-listen program (a separate, low-priority process) and reads back the words. Nothing is recorded, nothing
// goes on the internet and nothing is shown on screen by itself. It rests when OBS is struggling to keep up.
#pragma once

#include "core/bible.hpp"
#include "core/spoken.hpp"

#include <obs.hpp>

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct audio_resampler;

namespace laycue::scripture {

struct SoundSource {
	std::string uuid;
	std::string name;
};

// Every source that makes sound, by name.
std::vector<SoundSource> soundSources();

class VerseListener : public QObject {
	Q_OBJECT

public:
	enum class State {
		Off,
		Starting,
		Listening, // sound is arriving
		Quiet,     // connected, but no sound from the source
		Muted,     // the source is muted in OBS
		NoSource,  // the chosen source isn't in this scene collection
		Resting,   // OBS was dropping frames
		Failed,    // the listening program can't run here
		TooSlow,   // this computer can't keep up with the speech
	};

	explicit VerseListener(QObject *parent = nullptr);
	~VerseListener() override;

	// Whose chapters and verses to check against: the version in use.
	void setBible(std::shared_ptr<const Bible> bible) { bible_ = std::move(bible); }
	void setSource(const SoundSource &source);
	void start();
	void stop();
	bool on() const { return on_; }
	State state() const { return state_; }
	const std::vector<Reference> &suggestions() const { return suggestions_.list(); }
	void remove(const Reference &ref);
	void shown(const Reference &ref) { suggestions_.setLast(ref); }

signals:
	void stateChanged();
	void suggestionsChanged();

private:
	void setState(State state);
	void connectSource();
	void disconnectSource();
	void startProcess();
	void stopProcess();
	void fail(State state);
	void tick();
	bool sendSound(); // false if the program can't keep up
	void readWords();
	void watchObs(); // is OBS dropping frames? Checked every five seconds
	static void heard(void *param, obs_source_t *source, const struct audio_data *audio, bool muted);

	std::shared_ptr<const Bible> bible_;
	SoundSource chosen_;
	OBSWeakSourceAutoRelease source_; // the one the callback is on
	QProcess *process_ = nullptr;
	audio_resampler *resampler_ = nullptr;
	uint32_t rate_ = 0;
	QTimer timer_;
	QElapsedTimer clock_;
	Suggestions suggestions_;
	std::string partial_; // the sentence so far
	bool on_ = false;
	bool ready_ = false;
	State state_ = State::Off;
	double lastSound_ = 0.0; // seconds on clock_
	double lastConnect_ = 0.0;
	double restUntil_ = 0.0;
	double lastCheck_ = 0.0;
	uint32_t frames_ = 0, late_ = 0; // OBS's counts at the last check
	int badChecks_ = 0;              // in a row
	bool restingHelps_ = true;       // false once OBS dropped frames all through a rest: listening isn't why

	std::mutex mutex_;         // the sound arrives on OBS's audio thread
	std::vector<float> sound_; // one channel, at OBS's rate, not sent yet
	bool muted_ = false;
};

} // namespace laycue::scripture

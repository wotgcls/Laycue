// Listens to one OBS sound source and suggests the Bible verses the speaker names or quotes. It copies that source's
// sound to the laycue-listen program, which runs twice (see listen/main.cpp), and reads back the words. Nothing is
// recorded, nothing goes on the internet and nothing is shown on screen by itself.
#pragma once

#include "core/bible.hpp"
#include "core/dictation.hpp"
#include "core/spoken.hpp"

#include <obs.hpp>

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>

#include <array>
#include <future>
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
		Behind,    // this computer is too busy: some sound was left out to stay with the speaker
		Failed,    // the listening program can't run here
	};

	explicit VerseListener(QObject *parent = nullptr);
	~VerseListener() override;

	// Whose chapters and verses to check against: the version in use.
	void setBible(std::shared_ptr<const Bible> bible);
	void setSource(const SoundSource &source);
	void start();
	void stop();
	bool on() const { return on_; }
	State state() const { return state_; }
	std::vector<Reference> suggestions() const { return suggestions_.list(); }
	std::string words() const; // the last words heard, to show that it is listening
	void remove(const Reference &ref);
	void shown(const Reference &ref) { suggestions_.setLast(ref); }

signals:
	void stateChanged();
	void suggestionsChanged();
	void wordsChanged();

private:
	struct Program {
		QProcess *process = nullptr;
		bool ready = false;
		std::string partial; // the sentence so far
	};
	void setState(State state);
	void connectSource();
	void disconnectSource();
	bool startProgram(Suggestions::Ear ear);
	void stopProgram(Suggestions::Ear ear);
	void stopPrograms();
	void programEnded(Suggestions::Ear ear, const char *why);
	void fail(State state);
	void tick();
	void sendSound();
	void readWords(Suggestions::Ear ear);
	bool hear(Suggestions::Ear ear, const std::string &words, bool over, double now);
	void prepareQuotes();
	static void heard(void *param, obs_source_t *source, const struct audio_data *audio, bool muted);

	std::shared_ptr<const Bible> bible_;
	SoundSource chosen_;
	OBSWeakSourceAutoRelease source_; // the one the callback is on
	std::array<Program, 2> programs_; // Suggestions::Names and Suggestions::Words
	std::shared_ptr<const Bible> quotesFor_;
	std::shared_ptr<const QuoteIndex> quotes_;
	std::future<std::shared_ptr<const QuoteIndex>> quotesComing_;
	std::string before_; // the dictated sentence before the one that is going on
	audio_resampler *resampler_ = nullptr;
	QTimer timer_;
	QElapsedTimer clock_;
	Suggestions suggestions_;
	bool on_ = false;
	State state_ = State::Off;
	double lastSound_ = 0.0; // seconds on clock_
	double lastConnect_ = 0.0;
	double behindAt_ = -100.0;

	std::mutex mutex_;         // the sound arrives on OBS's audio thread
	std::vector<float> sound_; // one channel, at OBS's rate, not sent yet
	bool muted_ = false;
};

} // namespace laycue::scripture

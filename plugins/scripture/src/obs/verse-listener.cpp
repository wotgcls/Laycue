#include "obs/verse-listener.hpp"

#include <media-io/audio-resampler.h>
#include <obs-module.h>
#include <plugin-support.h>

#include <algorithm>
#include <cmath>

namespace laycue::scripture {

namespace {

constexpr uint32_t kSpeechRate = 16000;
constexpr size_t kMostWaiting = 5; // seconds of sound kept if the panel is held up
constexpr qint64 kMostBehind = 15 * kSpeechRate * 2;
constexpr double kRest = 60.0;
constexpr float kSilence = 0.001f; // -60 dB

// Frames OBS missed since it started, too late to draw or to encode.
uint32_t missedFrames()
{
	video_t *video = obs_get_video();
	return obs_get_lagged_frames() + (video ? video_output_get_skipped_frames(video) : 0);
}

constexpr double kStruggling = 0.05; // of its frames

} // namespace

std::vector<SoundSource> soundSources()
{
	std::vector<SoundSource> all;
	obs_enum_sources(
		[](void *param, obs_source_t *source) {
			const uint32_t flags = obs_source_get_output_flags(source);
			const char *uuid = obs_source_get_uuid(source);
			const char *name = obs_source_get_name(source);
			if ((flags & OBS_SOURCE_AUDIO) && uuid && name && *name)
				static_cast<std::vector<SoundSource> *>(param)->push_back({uuid, name});
			return true;
		},
		&all);
	std::sort(all.begin(), all.end(), [](const auto &a, const auto &b) { return a.name < b.name; });
	return all;
}

VerseListener::VerseListener(QObject *parent) : QObject(parent)
{
	clock_.start();
	timer_.setInterval(100);
	connect(&timer_, &QTimer::timeout, this, [this]() {
		try {
			tick();
		} catch (...) {
			obs_log(LOG_ERROR, "Laycue Scripture: listening stopped after an error");
			fail(State::Failed);
		}
	});
}

VerseListener::~VerseListener()
{
	stop();
}

void VerseListener::setState(State state)
{
	if (state == state_)
		return;
	state_ = state;
	emit stateChanged();
}

void VerseListener::setSource(const SoundSource &source)
{
	chosen_ = source;
	if (!on_)
		return;
	disconnectSource();
	partial_.clear();
	connectSource();
}

void VerseListener::start()
{
	if (on_)
		return;
	on_ = true;
	restUntil_ = 0.0;
	lastCheck_ = 0.0;
	badChecks_ = 0;
	// An OBS that has been missing frames all along isn't helped by resting.
	restingHelps_ = double(missedFrames()) <= kStruggling * double(obs_get_total_frames());
	lastSound_ = clock_.elapsed() / 1000.0;
	setState(State::Starting);
	connectSource();
	startProcess();
	if (on_) // it may have failed at once
		timer_.start();
}

void VerseListener::stop()
{
	on_ = false;
	timer_.stop();
	disconnectSource();
	stopProcess();
	const bool had = !suggestions_.list().empty();
	suggestions_.clear();
	setState(State::Off);
	if (had)
		emit suggestionsChanged();
}

void VerseListener::fail(State state)
{
	stop();
	setState(state);
}

void VerseListener::remove(const Reference &ref)
{
	suggestions_.remove(ref);
	emit suggestionsChanged();
}

// ---- The sound -----------------------------------------------------------------------------------------------

void VerseListener::connectSource()
{
	lastConnect_ = clock_.elapsed() / 1000.0;
	OBSSourceAutoRelease source = chosen_.uuid.empty() ? nullptr : obs_get_source_by_uuid(chosen_.uuid.c_str());
	// In another scene collection the same microphone has another id: go by its name.
	if (!source && !chosen_.name.empty())
		source = obs_get_source_by_name(chosen_.name.c_str());
	if (!source || obs_source_removed(source))
		return;
	source_ = obs_source_get_weak_source(source);
	obs_source_add_audio_capture_callback(source, &VerseListener::heard, this);
}

void VerseListener::disconnectSource()
{
	OBSSourceAutoRelease source = source_ ? obs_weak_source_get_source(source_) : nullptr;
	if (source) // once this returns, the callback isn't running any more
		obs_source_remove_audio_capture_callback(source, &VerseListener::heard, this);
	source_ = nullptr;
	std::lock_guard<std::mutex> lock(mutex_);
	sound_.clear();
	muted_ = false;
}

// OBS's audio thread: only copies.
void VerseListener::heard(void *param, obs_source_t *, const struct audio_data *audio, bool muted)
{
	try {
		auto *self = static_cast<VerseListener *>(param);
		if (!audio || !audio->data[0] || audio->frames == 0)
			return;
		size_t channels = 0;
		while (channels < MAX_AV_PLANES && audio->data[channels])
			++channels;
		std::lock_guard<std::mutex> lock(self->mutex_);
		self->muted_ = muted;
		if (muted)
			return;
		if (self->sound_.size() > kMostWaiting * 48000)
			self->sound_.clear();
		const size_t at = self->sound_.size();
		self->sound_.resize(at + audio->frames, 0.0f);
		// The first two channels: a stereo mix, or the front of a surround one.
		channels = std::min<size_t>(channels, 2);
		for (size_t c = 0; c < channels; ++c) {
			const auto *in = reinterpret_cast<const float *>(audio->data[c]);
			for (uint32_t i = 0; i < audio->frames; ++i)
				self->sound_[at + i] += in[i] / float(channels);
		}
	} catch (...) {
		// Out of memory: this bit of sound is lost, OBS carries on.
	}
}

// ---- The listening program -------------------------------------------------------------------------------------

void VerseListener::startProcess()
{
	stopProcess();
#ifdef _WIN32
	char *path = obs_module_file("listen/laycue-listen.exe");
#else
	char *path = obs_module_file("listen/laycue-listen");
#endif
	const QString program = QString::fromUtf8(path ? path : "");
	bfree(path);
	obs_audio_info audio = {};
	if (program.isEmpty() || !obs_get_audio_info(&audio)) {
		obs_log(LOG_WARNING, "Laycue Scripture: the listening program isn't installed");
		fail(State::Failed);
		return;
	}
	const resample_info from = {audio.samples_per_sec, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_MONO};
	const resample_info to = {kSpeechRate, AUDIO_FORMAT_16BIT, SPEAKERS_MONO};
	resampler_ = audio_resampler_create(&to, &from);
	rate_ = audio.samples_per_sec;
	if (!resampler_) {
		fail(State::Failed);
		return;
	}
	process_ = new QProcess(this);
	process_->setStandardErrorFile(QProcess::nullDevice());
	connect(process_, &QProcess::readyReadStandardOutput, this, [this]() {
		try {
			readWords();
		} catch (...) {
			obs_log(LOG_ERROR, "Laycue Scripture: could not read the words heard");
		}
	});
	// It should run until it is told to stop.
	const auto ended = [this, process = process_]() {
		if (process != process_)
			return; // one that was stopped already
		obs_log(LOG_WARNING, "Laycue Scripture: the listening program stopped (%s)",
			process_->errorString().toUtf8().constData());
		fail(State::Failed);
	};
	connect(process_, &QProcess::errorOccurred, this, ended, Qt::QueuedConnection);
	connect(process_, &QProcess::finished, this, ended, Qt::QueuedConnection);
	process_->start(program, QStringList());
	process_->write((listenPhrases() + "\n").c_str());
}

void VerseListener::stopProcess()
{
	ready_ = false;
	partial_.clear();
	if (process_) {
		process_->disconnect(this);
		QProcess *old = process_;
		process_ = nullptr;
		if (old->state() != QProcess::NotRunning) {
			old->kill(); // it keeps nothing, so there is nothing to finish
			old->waitForFinished(500);
		}
		old->deleteLater();
	}
	if (resampler_) {
		audio_resampler_destroy(resampler_);
		resampler_ = nullptr;
	}
}

void VerseListener::readWords()
{
	while (process_ && process_->canReadLine()) {
		const std::string line = process_->readLine().trimmed().toStdString();
		if (line.empty())
			continue;
		const std::string words = line.size() > 2 ? line.substr(2) : std::string();
		const double now = clock_.elapsed() / 1000.0;
		bool changed = false;
		if (line[0] == 'R') {
			ready_ = true;
			obs_log(LOG_INFO, "Laycue Scripture: listening for verses");
		} else if (line[0] == 'E') {
			obs_log(LOG_WARNING, "Laycue Scripture: the listening program can't start (%s)", words.c_str());
			fail(State::Failed);
			return;
		} else if (line[0] == 'P' && bible_) {
			partial_ = words;
			changed = suggestions_.partial(words, *bible_, now);
		} else if (line[0] == 'F' && bible_) {
			partial_.clear();
			changed = suggestions_.final(words, *bible_, now);
		}
		if (changed)
			emit suggestionsChanged();
	}
}

bool VerseListener::sendSound()
{
	std::vector<float> sound;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		sound.swap(sound_);
	}
	if (sound.empty() || !process_ || !resampler_)
		return true;
	if (std::any_of(sound.begin(), sound.end(), [](float s) { return std::fabs(s) > kSilence; }))
		lastSound_ = clock_.elapsed() / 1000.0;
	if (!ready_)
		return true; // the voice files are still loading: those first words are not kept
	const uint8_t *in[MAX_AV_PLANES] = {reinterpret_cast<const uint8_t *>(sound.data())};
	uint8_t *out[MAX_AV_PLANES] = {};
	uint32_t frames = 0;
	uint64_t offset = 0;
	if (audio_resampler_resample(resampler_, out, &frames, &offset, in, uint32_t(sound.size())) && out[0] && frames)
		process_->write(reinterpret_cast<const char *>(out[0]), qint64(frames) * 2);
	return process_->bytesToWrite() < kMostBehind;
}

// ---- Ten times a second ------------------------------------------------------------------------------------------

void VerseListener::watchObs()
{
	const double now = clock_.elapsed() / 1000.0;
	if (lastCheck_ > 0.0 && now - lastCheck_ < 5.0)
		return;
	const uint32_t frames = obs_get_total_frames();
	const uint32_t late = missedFrames();
	// Counts start again when OBS's video settings change.
	const bool known = lastCheck_ > 0.0 && frames > frames_ && late >= late_;
	const bool bad = known && double(late - late_) > kStruggling * double(frames - frames_);
	badChecks_ = bad ? badChecks_ + 1 : 0;
	lastCheck_ = now;
	frames_ = frames;
	late_ = late;
}

void VerseListener::tick()
{
	const double now = clock_.elapsed() / 1000.0;
	watchObs();
	if (restUntil_ > 0.0) {
		if (now < restUntil_)
			return;
		restUntil_ = 0.0;
		restingHelps_ = badChecks_ < 2; // still dropping frames without it: something else is the cause
		badChecks_ = 0;
		if (!restingHelps_)
			obs_log(LOG_INFO, "Laycue Scripture: OBS drops frames without listening too, so it goes on");
		setState(State::Starting);
		connectSource();
		startProcess();
		return;
	}
	if (badChecks_ >= 2 && restingHelps_) {
		obs_log(LOG_WARNING, "Laycue Scripture: OBS is dropping frames, listening rests for a minute");
		disconnectSource();
		stopProcess();
		restUntil_ = now + kRest;
		badChecks_ = 0;
		setState(State::Resting);
		return;
	}
	// The source was deleted, or the scene collection changed: look for it again.
	OBSSourceAutoRelease source = source_ ? obs_weak_source_get_source(source_) : nullptr;
	if (!source || obs_source_removed(source)) {
		if (source_)
			disconnectSource();
		if (now - lastConnect_ > 2.0)
			connectSource();
		if (!source_) {
			setState(State::NoSource);
			return;
		}
	}
	source = nullptr;
	if (!sendSound()) {
		obs_log(LOG_WARNING, "Laycue Scripture: this computer is too slow to listen for verses");
		fail(State::TooSlow);
		return;
	}
	if (!ready_) {
		setState(State::Starting);
		return;
	}
	// The words standing still means the reference is complete.
	if (bible_ && !partial_.empty() && suggestions_.partial(partial_, *bible_, now))
		emit suggestionsChanged();
	bool muted = false;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		muted = muted_;
	}
	setState(muted ? State::Muted : now - lastSound_ > 4.0 ? State::Quiet : State::Listening);
}

} // namespace laycue::scripture

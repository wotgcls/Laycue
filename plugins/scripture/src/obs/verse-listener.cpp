#include "obs/verse-listener.hpp"

#include <media-io/audio-resampler.h>
#include <obs-module.h>
#include <plugin-support.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace laycue::scripture {

namespace {

constexpr uint32_t kSpeechRate = 16000;
constexpr size_t kMostWaiting = 5; // seconds of sound kept if the panel is held up
constexpr qint64 kMostUnread = 2 * kSpeechRate * 2;
constexpr float kSilence = 0.001f; // -60 dB
constexpr Suggestions::Ear kEars[] = {Suggestions::Names, Suggestions::Words};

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
	connectSource();
}

void VerseListener::setBible(std::shared_ptr<const Bible> bible)
{
	bible_ = std::move(bible);
	if (on_)
		prepareQuotes();
}

// About a quarter of a second of work, so not on the UI thread.
void VerseListener::prepareQuotes()
{
	if (!bible_ || bible_ == quotesFor_ || quotesComing_.valid())
		return;
	quotesFor_ = bible_;
	quotesComing_ = std::async(std::launch::async, [bible = bible_]() {
		return std::shared_ptr<const QuoteIndex>(std::make_shared<QuoteIndex>(*bible));
	});
}

std::string VerseListener::words() const
{
	const std::string &now = programs_[Suggestions::Words].partial;
	return now.empty() || before_.empty() ? before_ + now : before_ + " " + now;
}

void VerseListener::start()
{
	if (on_)
		return;
	on_ = true;
	behindAt_ = -100.0;
	lastSound_ = clock_.elapsed() / 1000.0;
	setState(State::Starting);
	prepareQuotes();
	connectSource();
	obs_audio_info audio = {};
	const bool known = obs_get_audio_info(&audio);
	const resample_info from = {audio.samples_per_sec, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_MONO};
	const resample_info to = {kSpeechRate, AUDIO_FORMAT_16BIT, SPEAKERS_MONO};
	resampler_ = known ? audio_resampler_create(&to, &from) : nullptr;
	bool any = false;
	for (const Suggestions::Ear ear : kEars)
		any = (resampler_ && startProgram(ear)) || any;
	if (any)
		timer_.start();
	else
		fail(State::Failed);
}

void VerseListener::stop()
{
	on_ = false;
	timer_.stop();
	disconnectSource();
	stopPrograms();
	before_.clear();
	const bool had = !suggestions_.list().empty();
	suggestions_.clear();
	setState(State::Off);
	if (had)
		emit suggestionsChanged();
	emit wordsChanged();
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

bool VerseListener::startProgram(Suggestions::Ear ear)
{
#ifdef _WIN32
	char *path = obs_module_file("listen/laycue-listen.exe");
#else
	char *path = obs_module_file("listen/laycue-listen");
#endif
	const QString file = QString::fromUtf8(path ? path : "");
	bfree(path);
	if (file.isEmpty()) {
		obs_log(LOG_WARNING, "Laycue Scripture: the listening program isn't installed");
		return false;
	}
	auto *process = new QProcess(this);
	programs_[ear].process = process;
	process->setStandardErrorFile(QProcess::nullDevice());
	connect(process, &QProcess::readyReadStandardOutput, this, [this, ear]() {
		try {
			readWords(ear);
		} catch (...) {
			obs_log(LOG_ERROR, "Laycue Scripture: could not read the words heard");
		}
	});
	// It should run until it is told to stop.
	const auto ended = [this, ear, process]() {
		if (process == programs_[ear].process) // not one that was stopped already
			programEnded(ear, process->errorString().toUtf8().constData());
	};
	connect(process, &QProcess::errorOccurred, this, ended, Qt::QueuedConnection);
	connect(process, &QProcess::finished, this, ended, Qt::QueuedConnection);
	process->start(file, {ear == Suggestions::Words ? QStringLiteral("words") : QStringLiteral("names")});
	if (ear == Suggestions::Names)
		process->write((listenPhrases() + "\n").c_str());
	return true;
}

void VerseListener::stopProgram(Suggestions::Ear ear)
{
	QProcess *old = programs_[ear].process;
	programs_[ear] = Program();
	if (!old)
		return;
	old->disconnect(this);
	if (old->state() != QProcess::NotRunning) {
		old->kill(); // it keeps nothing, so there is nothing to finish
		old->waitForFinished(500);
	}
	old->deleteLater();
}

void VerseListener::stopPrograms()
{
	for (const Suggestions::Ear ear : kEars)
		stopProgram(ear);
	if (resampler_) {
		audio_resampler_destroy(resampler_);
		resampler_ = nullptr;
	}
}

// One can do without the other: it hears less, but it goes on.
void VerseListener::programEnded(Suggestions::Ear ear, const char *why)
{
	obs_log(LOG_WARNING, "Laycue Scripture: listening for %s stopped (%s)",
		ear == Suggestions::Words ? "words" : "names", why);
	stopProgram(ear);
	if (ear == Suggestions::Words) {
		before_.clear();
		emit wordsChanged();
	}
	if (!programs_[Suggestions::Names].process && !programs_[Suggestions::Words].process)
		fail(State::Failed);
}

void VerseListener::readWords(Suggestions::Ear ear)
{
	bool changed = false, words = false;
	while (programs_[ear].process && programs_[ear].process->canReadLine()) {
		const std::string line = programs_[ear].process->readLine().trimmed().toStdString();
		if (line.empty())
			continue;
		const std::string text = line.size() > 2 ? line.substr(2) : std::string();
		const double now = clock_.elapsed() / 1000.0;
		if (line[0] == 'R') {
			programs_[ear].ready = true;
			obs_log(LOG_INFO, "Laycue Scripture: listening for %s",
				ear == Suggestions::Words ? "words" : "names");
		} else if (line[0] == 'E') {
			programEnded(ear, text.c_str());
			return;
		} else if (line[0] == 'S') {
			behindAt_ = now;
		} else if (line[0] == 'P' || line[0] == 'F') {
			changed = hear(ear, text, line[0] == 'F', now) || changed;
			words = words || ear == Suggestions::Words;
		}
	}
	if (changed)
		emit suggestionsChanged();
	if (words)
		emit wordsChanged();
}

bool VerseListener::hear(Suggestions::Ear ear, const std::string &words, bool over, double now)
{
	programs_[ear].partial = over ? std::string() : words;
	if (!bible_)
		return false;
	if (ear == Suggestions::Names)
		return over ? suggestions_.final(words, *bible_, now) : suggestions_.partial(words, *bible_, now);
	const Dictated heard = readDictation(words);
	bool changed = over ? suggestions_.final(heard.words, *bible_, now, ear)
			    : suggestions_.partial(heard.words, *bible_, now, ear);
	if (!heard.unnamed.empty()) {
		const Unnamed &last = heard.unnamed.back();
		changed = suggestions_.unnamed(last.chapter, last.verse, *bible_, now) || changed;
	}
	if (quotes_) {
		const Reference quote = quotes_->find(before_ + " " + words);
		changed = (quote.valid() && suggestions_.quoted(quote, now)) || changed;
	}
	if (over)
		before_ = words;
	return changed;
}

void VerseListener::sendSound()
{
	std::vector<float> sound;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		sound.swap(sound_);
	}
	if (sound.empty() || !resampler_)
		return;
	if (std::any_of(sound.begin(), sound.end(), [](float s) { return std::fabs(s) > kSilence; }))
		lastSound_ = clock_.elapsed() / 1000.0;
	const uint8_t *in[MAX_AV_PLANES] = {reinterpret_cast<const uint8_t *>(sound.data())};
	uint8_t *out[MAX_AV_PLANES] = {};
	uint32_t frames = 0;
	uint64_t offset = 0;
	if (!audio_resampler_resample(resampler_, out, &frames, &offset, in, uint32_t(sound.size())) || !out[0] ||
	    !frames)
		return;
	for (Program &p : programs_) {
		// It always takes the sound in, unless this computer is at a standstill. Then this bit is lost.
		if (p.process && p.process->bytesToWrite() < kMostUnread)
			p.process->write(reinterpret_cast<const char *>(out[0]), qint64(frames) * 2);
	}
}

// ---- Ten times a second ------------------------------------------------------------------------------------------

void VerseListener::tick()
{
	const double now = clock_.elapsed() / 1000.0;
	if (quotesComing_.valid() && quotesComing_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
		quotes_ = quotesComing_.get();
		prepareQuotes(); // another version was picked in the meantime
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
	sendSound();
	if (!programs_[Suggestions::Names].ready && !programs_[Suggestions::Words].ready) {
		setState(State::Starting);
		return;
	}
	// The words standing still means the reference is complete.
	bool changed = false;
	if (bible_) {
		for (const Suggestions::Ear ear : kEars) {
			const std::string &partial = programs_[ear].partial;
			if (partial.empty())
				continue;
			const std::string words = ear == Suggestions::Words ? readDictation(partial).words : partial;
			changed = suggestions_.partial(words, *bible_, now, ear) || changed;
		}
	}
	if (changed)
		emit suggestionsChanged();
	bool muted = false;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		muted = muted_;
	}
	setState(muted                    ? State::Muted
		 : now - lastSound_ > 4.0 ? State::Quiet
		 : now - behindAt_ < 20.0 ? State::Behind
					  : State::Listening);
}

} // namespace laycue::scripture

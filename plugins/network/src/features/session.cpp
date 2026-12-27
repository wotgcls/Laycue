#include "features/session.hpp"

#include "obs/stream-stats.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QDateTime>

#include <algorithm>

namespace laycue::network {

namespace {
constexpr int kChartSeconds = 180;
constexpr int kStartupSeconds = 5; // the first seconds of a connection are never judged
constexpr int kLivePageSeconds = 60;
} // namespace

Session::Session(QObject *parent)
	: QObject(parent),
	  output_([this](OutputEvent event, int code, const QString &detail) { onOutputEvent(event, code, detail); })
{
	connect(&probe_, &QTcpSocket::connected, this, [this]() {
		probe_.abort();
		if (restart_.planned() || restart_.attempts() > 0)
			tryRestart();
	});
	timer_.setInterval(1000);
	connect(&timer_, &QTimer::timeout, this, &Session::tick);
	clock_.start();
	timer_.start();
}

void Session::setSettings(const Settings &settings)
{
	const bool adaptiveChanged = settings.adaptive != settings_.adaptive;
	settings_ = settings;
	if (!settings_.restart && restart_.planned())
		cancelRestart();
	if (!streaming_)
		return;
	if (adaptiveChanged) {
		if (settings_.adaptive)
			engageController(targetKbps_);
		else
			controller_.stop();
	} else if (controller_.active()) {
		AdaptiveConfig cfg;
		cfg.floorKbps = settings_.floorKbps;
		cfg.ceilingKbps = std::max(settings_.floorKbps, settings_.ceilingFromProfile
									? controller_.effectiveCeiling()
									: settings_.ceilingKbps);
		controller_.configure(cfg);
	}
}

void Session::engageController(int videoKbps)
{
	blockedByObsDynamic_ = false;
	if (!settings_.adaptive || videoKbps <= 0)
		return;
	if (obsDynamicBitrateEnabled()) {
		// Two controllers on one encoder would fight. Leave it to OBS's and say so.
		blockedByObsDynamic_ = true;
		return;
	}
	AdaptiveConfig cfg;
	const int ceiling = settings_.ceilingFromProfile ? videoKbps : settings_.ceilingKbps;
	cfg.ceilingKbps = std::max(ceiling, 600);
	cfg.floorKbps = std::min(settings_.floorKbps, cfg.ceilingKbps);
	controller_.configure(cfg);
	controller_.start(videoKbps);
}

void Session::onStarted(int videoKbps)
{
	streaming_ = true;
	secondsSinceStart_ = 0;
	targetKbps_ = videoKbps;
	monitor_.clear();
	health_ = HealthReport();
	chart_.clear();
	report_.start();
	lastReason_ = AdaptiveReason::None;
	engageController(videoKbps);
	watch_.start();
	stall_.start();
	wasStalled_ = false;
	output_.attach();
	const bool byLaycue = restarted_;
	cancelRestart();
	sinceStart_.invalidate();
	emit streamStarted();
	emit guardEvent(int(byLaycue ? GuardEvent::Restarted : GuardEvent::Started), QString());
}

void Session::onStopped()
{
	streaming_ = false;
	lastSeconds_ = secondsSinceStart_;
	output_.detach();
	page_.cancel();
	const StreamReport report = report_.finish();
	controller_.stop();
	blockedByObsDynamic_ = false;
	targetKbps_ = 0;
	health_ = HealthReport();
	emit streamStopped(report);
}

void Session::onOutputEvent(OutputEvent event, int code, const QString &detail)
{
	switch (event) {
	case OutputEvent::Lost:
		emit guardEvent(int(GuardEvent::Lost), detail);
		break;
	case OutputEvent::Reconnected:
		emit guardEvent(int(GuardEvent::Reconnected), detail);
		checkLivePage(); // this is exactly when YouTube may have ended the broadcast
		break;
	case OutputEvent::Stopped:
		if (code == 0)
			emit guardEvent(int(GuardEvent::Stopped), detail);
		else
			emit guardEvent(int(GuardEvent::StoppedByError),
					detail.isEmpty() ? QStringLiteral("code %1").arg(code) : detail);
		if (restart_.stopped(settings_.restart, code, std::max(secondsSinceStart_, lastSeconds_)))
			emit guardEvent(int(GuardEvent::Restarting), QString());
		break;
	}
}

void Session::cancelRestart()
{
	restart_.cancel();
	restarted_ = false;
	probe_.abort();
}

// Once a second while OBS is not streaming.
void Session::restartTick()
{
	if (!restart_.planned() || !restart_.tick())
		return;
	if (restart_.gaveUp())
		emit guardEvent(int(GuardEvent::RestartGaveUp), QString());
	// OBS shows a message box for every start that fails, so first see that the server answers.
	const ServerAddress server = serverAddress(streamServer());
	if (server.host.empty()) {
		tryRestart();
		return;
	}
	probe_.abort();
	probe_.connectToHost(QString::fromStdString(server.host), quint16(server.port));
}

void Session::tryRestart()
{
	if (streaming_ || !settings_.restart || (sinceStart_.isValid() && sinceStart_.elapsed() < 45000))
		return;
	restarted_ = true;
	noteStarting();
	startStream();
}

void Session::shutDown()
{
	cancelRestart();
	timer_.stop();
	output_.detach();
	page_.cancel();
}

void Session::checkLivePage()
{
	if (settings_.youtubeChannel.empty())
		return;
	page_.ask(QString::fromStdString(settings_.youtubeChannel), [this](LiveState state) { onLiveAnswer(state); });
}

void Session::onLiveAnswer(LiveState state)
{
	liveCheckedAt_ = QDateTime::currentSecsSinceEpoch();
	const bool wasAlarmed = watch_.alarmed();
	if (streaming_) {
		if (watch_.add(state, secondsSinceStart_))
			emit guardEvent(int(GuardEvent::EndedOnYouTube), QString());
		else if (wasAlarmed && !watch_.alarmed())
			emit guardEvent(int(GuardEvent::BackOnYouTube), QString());
	} else {
		watch_.start();
		watch_.add(state, 0);
	}
	emit liveChecked();
}

void Session::tryFullBitrate()
{
	controller_.resetLimits();
}

void Session::tick()
{
	try {
		const qint64 now = clock_.elapsed();
		const double dt = std::clamp(double(now - lastMs_) / 1000.0, 0.2, 3.0);
		lastMs_ = now;

		StreamSnapshot snap;
		const bool live = readStreamSnapshot(snap);
		if (live && !streaming_) {
			onStarted(snap.videoKbps);
			lastBytes_ = snap.totalBytes;
			lastDropped_ = snap.droppedFrames;
			lastFrames_ = snap.totalFrames;
			emit updated();
			return;
		}
		if (!live && streaming_) {
			onStopped();
			emit updated();
			return;
		}
		if (!live) {
			restartTick();
			emit updated(); // lets the panel keep its "not streaming" view fresh
			return;
		}

		++secondsSinceStart_;
		targetKbps_ = snap.videoKbps;
		const uint64_t bytes = snap.totalBytes >= lastBytes_ ? snap.totalBytes - lastBytes_ : 0;
		LiveSample s;
		s.sentKbps = double(bytes) * 8.0 / dt / 1000.0;
		s.targetKbps = double(snap.videoKbps + settings_.audioKbps);
		s.droppedFrames = std::max(0, snap.droppedFrames - lastDropped_);
		s.totalFrames = std::max(0, snap.totalFrames - lastFrames_);
		s.congestion = snap.congestion;
		lastBytes_ = snap.totalBytes;
		lastDropped_ = snap.droppedFrames;
		lastFrames_ = snap.totalFrames;

		if (secondsSinceStart_ > kStartupSeconds) {
			if (stall_.add(bytes)) {
				wasStalled_ = true;
				emit guardEvent(int(GuardEvent::Stalled), QString());
			} else if (wasStalled_ && !stall_.stalled()) {
				wasStalled_ = false;
				emit guardEvent(int(GuardEvent::Flowing), QString());
			}
		}
		if (secondsSinceStart_ % kLivePageSeconds == 0)
			checkLivePage();

		if (secondsSinceStart_ > kStartupSeconds) {
			monitor_.add(s);
			report_.add(s);
			health_ = monitor_.report();
		}
		chart_.push_back({s.sentKbps, double(snap.videoKbps), s.droppedFrames > 0});
		while (chart_.size() > size_t(kChartSeconds))
			chart_.pop_front();

		if (controller_.active() && secondsSinceStart_ > kStartupSeconds) {
			AdaptiveSample a;
			a.congestion = s.congestion;
			a.droppedFrames = s.droppedFrames;
			a.totalFrames = s.totalFrames;
			a.sentKbps = std::max(0.0, s.sentKbps - double(settings_.audioKbps));
			const AdaptiveDecision d = controller_.update(a);
			if (d.change) {
				const int from = snap.videoKbps;
				if (setLiveVideoBitrate(d.newKbps)) {
					targetKbps_ = d.newKbps;
					lastReason_ = d.reason;
					report_.bitrateChanged(d.newKbps);
					emit bitrateChanged(from, d.newKbps, int(d.reason));
				}
			} else if (d.reason == AdaptiveReason::Rejected) {
				lastReason_ = d.reason;
				emit adaptiveStopped(int(d.reason));
			}
		}
		emit updated();
	} catch (...) {
		obs_log(LOG_ERROR, "Laycue Network: could not read the stream");
	}
}

} // namespace laycue::network

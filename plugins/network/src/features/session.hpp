// The live side of the Network plugin: once a second it reads how the stream is doing, keeps the health
// score and the report, and (if the operator turned auto-adjust on) lets the controller change the bitrate.
// UI thread only.
#pragma once

#include "core/adaptive.hpp"
#include "core/guard.hpp"
#include "core/health.hpp"
#include "core/network-settings.hpp"
#include "core/report.hpp"
#include "features/live-page.hpp"
#include "obs/output-watch.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

#include <deque>

namespace laycue::network {

// One point of the live chart.
struct ChartPoint {
	double sentKbps = 0.0;
	double targetKbps = 0.0; // video bitrate setting
	bool dropped = false;    // frames were dropped in this second
};

// What Stream Guard noticed. Started, stopped and back are only written down; the others raise the alarm.
enum class GuardEvent {
	Started,
	Stopped,
	Lost,
	Reconnected,
	StoppedByError,
	Stalled,
	Flowing,
	EndedOnYouTube,
	BackOnYouTube,
	Restarting, // OBS stopped by itself and Laycue will press Start again
	Restarted,
	RestartGaveUp
};

class Session : public QObject {
	Q_OBJECT

public:
	explicit Session(QObject *parent = nullptr);

	// The operator changed settings (auto-adjust on or off, floor, ceiling).
	void setSettings(const Settings &settings);

	bool streaming() const { return streaming_; }
	int targetKbps() const { return targetKbps_; }
	int ceilingKbps() const { return controller_.active() ? controller_.effectiveCeiling() : 0; }
	bool adaptiveActive() const { return controller_.active(); }
	bool adaptiveFrozen() const { return controller_.frozen(); }
	bool blockedByObsDynamic() const { return blockedByObsDynamic_; }
	const HealthReport &health() const { return health_; }
	const std::deque<ChartPoint> &chart() const { return chart_; }
	AdaptiveReason lastReason() const { return lastReason_; }

	// Stream Guard: what the public live page said last, and when (seconds since 1970, 0: not asked yet).
	LiveState liveState() const { return watch_.state(); }
	long long liveCheckedAt() const { return liveCheckedAt_; }
	void shutDown(); // OBS is closing: stop listening
	bool restarting() const { return restart_.planned(); }
	void cancelRestart();                        // the operator took over
	void noteStarting() { sinceStart_.start(); } // OBS is connecting, whoever pressed Start
	void checkLivePage();                        // now, whether streaming or not

	// Forget the levels the controller learned were too high ("try full bitrate").
	void tryFullBitrate();

signals:
	void updated();
	void streamStarted();
	void streamStopped(const laycue::network::StreamReport &report);
	void bitrateChanged(int fromKbps, int toKbps, int reason); // reason is an AdaptiveReason
	void adaptiveStopped(int reason);
	void liveChecked();
	// Something the operator must see. `event` is a GuardEvent.
	void guardEvent(int event, const QString &detail);

private:
	void tick();
	void onStarted(int videoKbps);
	void onStopped();
	void engageController(int videoKbps);
	void onOutputEvent(OutputEvent event, int code, const QString &detail);
	void onLiveAnswer(LiveState state);
	void restartTick();
	void tryRestart();

	Settings settings_;
	QTimer timer_;
	QElapsedTimer clock_;
	qint64 lastMs_ = 0;

	bool streaming_ = false;
	uint64_t lastBytes_ = 0;
	int lastDropped_ = 0;
	int lastFrames_ = 0;
	int targetKbps_ = 0;
	int secondsSinceStart_ = 0;
	bool blockedByObsDynamic_ = false;

	HealthMonitor monitor_;
	HealthReport health_;
	ReportBuilder report_;
	AdaptiveController controller_;
	AdaptiveReason lastReason_ = AdaptiveReason::None;
	std::deque<ChartPoint> chart_;

	OutputWatch output_;
	LivePage page_;
	LiveWatch watch_;
	StallWatch stall_;
	bool wasStalled_ = false;
	RestartPlan restart_;
	bool restarted_ = false;   // the stream that is starting was started by Laycue
	QElapsedTimer sinceStart_; // never press Start again while OBS is still connecting
	QTcpSocket probe_;         // is the streaming server reachable? Asked before pressing Start
	int lastSeconds_ = 0;      // how long the stream that just ended ran
	long long liveCheckedAt_ = 0;
};

} // namespace laycue::network

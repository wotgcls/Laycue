// Listens to the stream output while it runs: lost connection, connected again, stopped and why. OBS sends these on
// its own threads; the handler is always called on the UI thread. Also reads and repairs OBS's connection settings.
#pragma once

#include "core/guard.hpp"

#include <obs.h>

#include <QObject>
#include <QString>

#include <functional>

namespace laycue::network {

enum class OutputEvent { Lost, Reconnected, Stopped };

class OutputWatch : public QObject {
public:
	// `code` is OBS's stop code (0: stopped normally); `detail` is OBS's own words, if it gave any.
	using Handler = std::function<void(OutputEvent event, int code, const QString &detail)>;

	explicit OutputWatch(Handler handler, QObject *parent = nullptr);
	~OutputWatch() override;

	void attach(); // to the running stream
	void detach();

private:
	static void onLost(void *data, calldata_t *cd);
	static void onReconnected(void *data, calldata_t *cd);
	static void onStopped(void *data, calldata_t *cd);
	void post(OutputEvent event, int code, const QString &detail);

	Handler handler_;
	obs_weak_output_t *output_ = nullptr;
};

ConnectionSettings readConnectionSettings();
// Puts OBS's reconnect settings back to safe values in the current profile. Only called from the operator's click.
bool repairConnectionSettings();

// Where the profile streams to ("rtmps://..."), or empty.
std::string streamServer();
// Presses OBS's own Start Streaming.
void startStream();

} // namespace laycue::network

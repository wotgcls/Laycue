#include "obs/output-watch.hpp"

#include "obs/stream-stats.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.hpp>
#include <plugin-support.h>
#include <util/config-file.h>

#include <QMetaObject>

namespace laycue::network {

OutputWatch::OutputWatch(Handler handler, QObject *parent) : QObject(parent), handler_(std::move(handler)) {}

OutputWatch::~OutputWatch()
{
	detach();
}

void OutputWatch::attach()
{
	detach();
	OBSOutputAutoRelease output = obs_frontend_get_streaming_output();
	if (!output)
		return;
	output_ = obs_output_get_weak_output(output);
	signal_handler_t *signals_ = obs_output_get_signal_handler(output);
	signal_handler_connect(signals_, "reconnect", onLost, this);
	signal_handler_connect(signals_, "reconnect_success", onReconnected, this);
	signal_handler_connect(signals_, "stop", onStopped, this);
}

void OutputWatch::detach()
{
	if (!output_)
		return;
	OBSOutputAutoRelease output = obs_weak_output_get_output(output_);
	if (output) {
		signal_handler_t *signals_ = obs_output_get_signal_handler(output);
		signal_handler_disconnect(signals_, "reconnect", onLost, this);
		signal_handler_disconnect(signals_, "reconnect_success", onReconnected, this);
		signal_handler_disconnect(signals_, "stop", onStopped, this);
	}
	obs_weak_output_release(output_);
	output_ = nullptr;
}

void OutputWatch::post(OutputEvent event, int code, const QString &detail)
{
	try {
		QMetaObject::invokeMethod(
			this,
			[this, event, code, detail]() {
				if (handler_)
					handler_(event, code, detail);
			},
			Qt::QueuedConnection);
	} catch (...) {
		obs_log(LOG_ERROR, "Laycue Network: could not note a stream event");
	}
}

void OutputWatch::onLost(void *data, calldata_t *)
{
	static_cast<OutputWatch *>(data)->post(OutputEvent::Lost, 0, QString());
}

void OutputWatch::onReconnected(void *data, calldata_t *)
{
	static_cast<OutputWatch *>(data)->post(OutputEvent::Reconnected, 0, QString());
}

void OutputWatch::onStopped(void *data, calldata_t *cd)
{
	const char *error = calldata_string(cd, "last_error");
	static_cast<OutputWatch *>(data)->post(OutputEvent::Stopped, int(calldata_int(cd, "code")),
					       error ? QString::fromUtf8(error) : QString());
}

ConnectionSettings readConnectionSettings()
{
	ConnectionSettings s;
	config_t *config = obs_frontend_get_profile_config();
	if (!config)
		return s;
	s.reconnect = config_get_bool(config, "Output", "Reconnect");
	s.retryDelaySeconds = int(config_get_uint(config, "Output", "RetryDelay"));
	s.maxRetries = int(config_get_uint(config, "Output", "MaxRetries"));
	const char *ip = config_get_string(config, "Output", "BindIP");
	s.bindIp = ip ? ip : "default";
	s.videoKbps = profileVideoBitrate();
	return s;
}

bool repairConnectionSettings()
{
	config_t *config = obs_frontend_get_profile_config();
	if (!config)
		return false;
	config_set_bool(config, "Output", "Reconnect", true);
	config_set_uint(config, "Output", "RetryDelay", 2);
	config_set_uint(config, "Output", "MaxRetries", 25);
	config_set_string(config, "Output", "BindIP", "default");
	return config_save_safe(config, "tmp", nullptr) == CONFIG_SUCCESS;
}

std::string streamServer()
{
	obs_service_t *service = obs_frontend_get_streaming_service(); // borrowed: OBS keeps it
	const char *url = service ? obs_service_get_connect_info(service, OBS_SERVICE_CONNECT_INFO_SERVER_URL)
				  : nullptr;
	return url ? url : "";
}

void startStream()
{
	if (!obs_frontend_streaming_active())
		obs_frontend_streaming_start();
}

} // namespace laycue::network

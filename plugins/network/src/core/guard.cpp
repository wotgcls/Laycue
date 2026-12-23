#include "core/guard.hpp"

#include <cctype>

namespace laycue::network {

namespace {

bool contains(const std::string &s, const char *what)
{
	return s.find(what) != std::string::npos;
}

bool safeName(const std::string &s)
{
	if (s.empty() || s.size() > 100)
		return false;
	for (const char c : s) {
		const auto u = static_cast<unsigned char>(c);
		if (!std::isalnum(u) && c != '-' && c != '_' && c != '.' && u < 0x80)
			return false;
	}
	return true;
}

} // namespace

std::string livePageAddress(const std::string &typed)
{
	std::string s = typed;
	while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
		s.erase(s.begin());
	while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
		s.pop_back();
	const size_t host = s.find("youtube.com/");
	if (host != std::string::npos)
		s = s.substr(host + 12);
	else if (contains(s, "://"))
		return std::string();
	const size_t end = s.find_first_of("?#");
	if (end != std::string::npos)
		s = s.substr(0, end);
	const std::string base = "https://www.youtube.com/";
	bool channel = false;
	if (s.rfind("channel/", 0) == 0) {
		s = s.substr(8);
		channel = true;
	}
	const size_t slash = s.find('/');
	if (slash != std::string::npos)
		s = s.substr(0, slash);
	if (channel || (s.size() == 24 && s.rfind("UC", 0) == 0))
		return safeName(s) ? base + "channel/" + s + "/live" : std::string();
	if (!s.empty() && s.front() == '@')
		s = s.substr(1);
	return safeName(s) ? base + "@" + s + "/live" : std::string();
}

LiveState readLivePage(const std::string &html)
{
	// Waiting for a scheduled stream: the page knows the video but it is not on air.
	if (contains(html, "\"isLiveNow\":false") || contains(html, "LIVE_STREAM_OFFLINE"))
		return LiveState::Upcoming;
	if (contains(html, "\"isLive\":true") || contains(html, "\"isLiveNow\":true"))
		return LiveState::Live;
	// With nothing live, YouTube shows the channel itself. Only that counts as offline.
	if (contains(html, "rel=\"canonical\" href=\"https://www.youtube.com/channel/") ||
	    contains(html, "rel=\"canonical\" href=\"https://www.youtube.com/@"))
		return LiveState::Offline;
	return LiveState::Unknown;
}

void LiveWatch::start()
{
	*this = LiveWatch();
}

bool LiveWatch::add(LiveState state, int secondsStreaming)
{
	last_ = state;
	if (state == LiveState::Live) {
		seenLive_ = true;
		alarmed_ = false; // it came back: a later loss raises a new alarm
		offlineInARow_ = 0;
		return false;
	}
	if (state == LiveState::Unknown)
		return false;
	++offlineInARow_;
	// Lost after being live: two answers in a row. Never went live: give the platform four minutes first.
	const bool lost = offlineInARow_ >= 2 && (seenLive_ || secondsStreaming >= 240);
	if (!lost || alarmed_)
		return false;
	alarmed_ = true;
	return true;
}

void StallWatch::start()
{
	quiet_ = 0;
}

bool StallWatch::add(unsigned long long bytesSent)
{
	if (bytesSent > 0) {
		quiet_ = 0;
		return false;
	}
	if (quiet_ <= kStallSeconds)
		++quiet_;
	return quiet_ == kStallSeconds;
}

std::vector<GuardIssue> checkConnection(const ConnectionSettings &s)
{
	std::vector<GuardIssue> issues;
	if (!s.reconnect)
		issues.push_back(GuardIssue::ReconnectOff);
	else {
		if (s.maxRetries < 20)
			issues.push_back(GuardIssue::FewRetries);
		if (s.retryDelaySeconds > 10)
			issues.push_back(GuardIssue::LongDelay);
	}
	if (!s.bindIp.empty() && s.bindIp != "default")
		issues.push_back(GuardIssue::BoundToOneNetwork);
	if (s.videoKbps > 0 && s.uploadMbps > 0.0 && double(s.videoKbps) > s.uploadMbps * 1000.0 * 0.75)
		issues.push_back(GuardIssue::BitrateTooHigh);
	return issues;
}

bool canFix(GuardIssue issue)
{
	return issue != GuardIssue::BitrateTooHigh;
}

} // namespace laycue::network

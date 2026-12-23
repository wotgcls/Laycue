// Stream Guard's rules: is the broadcast really live on YouTube, has OBS stopped sending, and are OBS's own settings
// safe for a long stream? Pure logic: no libobs, no Qt.
#pragma once

#include <string>
#include <vector>

namespace laycue::network {

// What a channel's public live page says. Unknown: the page could not be read (never treated as "offline").
enum class LiveState { Unknown = 0, Live = 1, Offline = 2, Upcoming = 3 };

// The address of a channel's live page from what the operator typed: "@church", "youtube.com/@church",
// "https://www.youtube.com/channel/UC..." or a bare "UC..." id. Empty when it is none of these.
std::string livePageAddress(const std::string &typed);

LiveState readLivePage(const std::string &html);

// Watches the live page during one stream and says when to raise the alarm. A single odd answer never does it.
class LiveWatch {
public:
	void start();
	// `secondsStreaming`: how long OBS has been sending. True when the alarm should be raised now (once per loss).
	bool add(LiveState state, int secondsStreaming);
	LiveState state() const { return last_; }
	bool seenLive() const { return seenLive_; }
	bool alarmed() const { return alarmed_; }

private:
	LiveState last_ = LiveState::Unknown;
	bool seenLive_ = false;
	bool alarmed_ = false;
	int offlineInARow_ = 0;
};

// OBS says it is streaming but nothing leaves the computer.
class StallWatch {
public:
	void start();
	// One second's worth of sent bytes. True on the second the stall is noticed.
	bool add(unsigned long long bytesSent);
	bool stalled() const { return quiet_ >= kStallSeconds; }
	static constexpr int kStallSeconds = 8;

private:
	int quiet_ = 0;
};

// OBS's own connection settings, from the profile.
struct ConnectionSettings {
	bool reconnect = true;
	int retryDelaySeconds = 2;
	int maxRetries = 25;
	std::string bindIp = "default";
	int videoKbps = 0;       // 0: not known
	double uploadMbps = 0.0; // the slowest part of the last speed test, 0: never tested
};

enum class GuardIssue { ReconnectOff, FewRetries, LongDelay, BoundToOneNetwork, BitrateTooHigh };
std::vector<GuardIssue> checkConnection(const ConnectionSettings &s);
// The issues Laycue can put right with one click (the bitrate is changed from the recommendation instead).
bool canFix(GuardIssue issue);

} // namespace laycue::network

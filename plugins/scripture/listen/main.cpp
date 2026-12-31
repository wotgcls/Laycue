// laycue-listen: turns speech into words for the Bible panel's "Listen for verses". It is a small program of its own, so
// that if a speech recogniser ever fails, OBS and the stream carry on. The panel starts it twice, once for each way of
// listening, and stops it:
//
//   laycue-listen names   Vosk, listening only for the words of Bible references
//   laycue-listen words   TinyASR, taking dictation
//
//   in:  one line of JSON (the phrases to listen for, "names" only), then sound: 16 kHz, one channel, 16-bit, until it
//        is closed
//   out: "R" ready, "P words" the sentence so far, "F words" a finished sentence, "S" it fell behind and left some sound
//        out, "E reason" it can't work
//
// The libraries and voice files are beside this program. It uses no network and keeps no sound.
#include <tinyasr.h>

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace {

constexpr size_t kSecond = 16000;

// The sound that is waiting. A thread of its own takes it in, so the panel never has to wait, and a computer that is
// busy for a while doesn't leave this program further and further behind: old sound is left out instead, because a
// verse that comes up late is worse than one that is missed.
class Sound {
public:
	void read()
	{
		std::vector<char> in(3200); // a tenth of a second
		size_t n = 0;
		while ((n = std::fread(in.data(), 1, in.size(), stdin)) > 1) {
			const auto *samples = reinterpret_cast<const int16_t *>(in.data());
			std::lock_guard<std::mutex> lock(mutex_);
			waiting_.insert(waiting_.end(), samples, samples + n / 2);
			// While the voice files load, nothing is thrown away: catching up takes a moment.
			if (live_ && waiting_.size() > kMost) {
				waiting_.erase(waiting_.begin(), waiting_.end() - long(kKept));
				skipped_ = true;
			}
			if (waiting_.size() > 10 * kSecond)
				waiting_.erase(waiting_.begin(), waiting_.end() - long(10 * kSecond));
			ready_.notify_one();
		}
		std::lock_guard<std::mutex> lock(mutex_);
		over_ = true;
		ready_.notify_one();
	}

	// The next fifth of a second or so. False when the sound is over.
	bool next(std::vector<int16_t> &out, bool &skipped)
	{
		std::unique_lock<std::mutex> lock(mutex_);
		live_ = live_ || waiting_.size() < kSecond;
		ready_.wait(lock, [this]() { return over_ || waiting_.size() >= kChunk; });
		const size_t n = std::min(waiting_.size(), kChunk);
		out.assign(waiting_.begin(), waiting_.begin() + long(n));
		waiting_.erase(waiting_.begin(), waiting_.begin() + long(n));
		skipped = skipped_;
		skipped_ = false;
		return n > 0;
	}

private:
	static constexpr size_t kChunk = kSecond / 5;
	static constexpr size_t kMost = 4 * kSecond;
	static constexpr size_t kKept = 2 * kSecond;
	std::mutex mutex_;
	std::condition_variable ready_;
	std::deque<int16_t> waiting_;
	bool live_ = false; // it has caught up once
	bool over_ = false;
	bool skipped_ = false;
};

struct Vosk {
	void (*setLogLevel)(int) = nullptr;
	void *(*modelNew)(const char *) = nullptr;
	void *(*recognizerNew)(void *, float, const char *) = nullptr;
	int (*accept)(void *, const char *, int) = nullptr;
	const char *(*result)(void *) = nullptr;
	const char *(*partial)(void *) = nullptr;
	const char *(*finalResult)(void *) = nullptr;
};

void say(char kind, const std::string &text = std::string())
{
	std::printf("%c%s%s\n", kind, text.empty() ? "" : " ", text.c_str());
	std::fflush(stdout);
}

// Says what is new in the sentence so far.
void sayPartial(const std::string &words, std::string &last)
{
	if (words != last && !words.empty())
		say('P', words);
	last = words;
}

// The words in Vosk's answer: {"text" : "john chapter three"}. They are plain lower-case words, never quoted.
std::string wordsIn(const char *json, const char *key)
{
	if (!json)
		return std::string();
	const std::string text(json);
	const std::string name = std::string("\"") + key + "\"";
	const size_t at = text.rfind(name);
	const size_t open = at == std::string::npos ? at : text.find('"', at + name.size());
	const size_t close = open == std::string::npos ? open : text.find('"', open + 1);
	return close == std::string::npos ? std::string() : text.substr(open + 1, close - open - 1);
}

#ifdef _WIN32
using Library = HMODULE;

// Works from this program's own folder, so the voice files are found whatever the user's name is.
bool goHome()
{
	std::vector<wchar_t> path(32768);
	const DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
	std::wstring home(path.data(), n);
	const size_t slash = home.find_last_of(L"\\/");
	return slash != std::wstring::npos && SetCurrentDirectoryW(home.substr(0, slash).c_str());
}

Library openLibrary(const wchar_t *name)
{
	std::vector<wchar_t> home(32768);
	const DWORD n = GetCurrentDirectoryW(DWORD(home.size()), home.data());
	const std::wstring path = std::wstring(home.data(), n) + L"\\" + name;
	return LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
}

template<typename Fn> bool find(Library lib, const char *name, Fn &fn)
{
	fn = reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(lib, name)));
	return fn != nullptr;
}

Library openVosk()
{
	return openLibrary(L"libvosk.dll");
}

#else
using Library = void *;

bool goHome()
{
	char path[4096] = {};
#ifdef __APPLE__
	uint32_t size = sizeof(path);
	if (_NSGetExecutablePath(path, &size) != 0)
		return false;
#else
	if (readlink("/proc/self/exe", path, sizeof(path) - 1) <= 0)
		return false;
#endif
	char *slash = std::strrchr(path, '/');
	if (!slash)
		return false;
	*slash = '\0';
	return chdir(path) == 0;
}

Library openVosk()
{
#ifdef __APPLE__
	return dlopen("./libvosk.dylib", RTLD_NOW);
#else
	return dlopen("./libvosk.so", RTLD_NOW);
#endif
}

template<typename Fn> bool find(Library lib, const char *name, Fn &fn)
{
	fn = reinterpret_cast<Fn>(dlsym(lib, name));
	return fn != nullptr;
}

#endif

int listenForNames(Sound &sound, const std::string &phrases)
{
	const Library lib = openVosk();
	Vosk vosk;
	if (!lib || !find(lib, "vosk_set_log_level", vosk.setLogLevel) || !find(lib, "vosk_model_new", vosk.modelNew) ||
	    !find(lib, "vosk_recognizer_new_grm", vosk.recognizerNew) ||
	    !find(lib, "vosk_recognizer_accept_waveform", vosk.accept) ||
	    !find(lib, "vosk_recognizer_result", vosk.result) ||
	    !find(lib, "vosk_recognizer_partial_result", vosk.partial) ||
	    !find(lib, "vosk_recognizer_final_result", vosk.finalResult)) {
		say('E', "library");
		return 1;
	}
	vosk.setLogLevel(-1);
	void *model = vosk.modelNew("model");
	void *recognizer = model ? vosk.recognizerNew(model, float(kSecond), phrases.c_str()) : nullptr;
	if (!recognizer) {
		say('E', "voice");
		return 1;
	}
	say('R');

	std::vector<int16_t> in;
	std::string last;
	bool skipped = false;
	while (sound.next(in, skipped)) {
		if (skipped)
			say('S');
		const int over = vosk.accept(recognizer, reinterpret_cast<const char *>(in.data()), int(in.size() * 2));
		if (over > 0) {
			last.clear();
			const std::string words = wordsIn(vosk.result(recognizer), "text");
			if (!words.empty())
				say('F', words);
		} else if (over == 0) {
			sayPartial(wordsIn(vosk.partial(recognizer), "partial"), last);
		}
	}
	const std::string words = wordsIn(vosk.finalResult(recognizer), "text");
	if (!words.empty())
		say('F', words);
	return 0; // leaving frees everything
}

// The words in one of TinyASR's events, which are JSON: every "text":"…" in it.
std::string textsIn(const std::string &event)
{
	static const std::string key = "\"text\":\"";
	std::string all;
	for (size_t at = event.find(key); at != std::string::npos; at = event.find(key, at)) {
		std::string word;
		for (at += key.size(); at < event.size() && event[at] != '"'; ++at) {
			if (event[at] == '\\')
				++at;
			if (at < event.size() && static_cast<unsigned char>(event[at]) >= ' ')
				word += event[at];
		}
		all += (all.empty() || word.empty() || word[0] == ' ' ? "" : " ") + word;
	}
	return all;
}

// What happened since the last time: finished sentences and the one that is going on.
void sayEvents(const char *json, std::string &last)
{
	static const std::string start = "{\"type\":\"";
	const std::string events = json ? json : "";
	for (size_t at = events.find(start); at != std::string::npos;) {
		const size_t next = events.find(start, at + 1);
		const std::string event = events.substr(at, next == std::string::npos ? next : next - at);
		if (event.compare(start.size(), 7, "commit\"") == 0) {
			const std::string words = textsIn(event);
			if (!words.empty())
				say('F', words);
			last.clear();
		} else if (event.compare(start.size(), 8, "partial\"") == 0) {
			sayPartial(textsIn(event), last);
		}
		at = next;
	}
}

int takeDictation(Sound &sound)
{
	char error[512] = {};
	tinyasr_models *models = tinyasr_load_file("words/english.tzf", "words/silero_vad.onnx", error, sizeof(error));
	// "Low CPU": it checks the sentence so far a little less often, and hears just as well. On a slow computer it
	// also makes those checks rarer by itself.
	tinyasr_session *session = models ? tinyasr_session_new(models, "en", nullptr, 0, 1, error, sizeof(error))
					  : nullptr;
	if (!session) {
		say('E', "voice");
		return 1;
	}
	tinyasr_set_threads(models, 1); // the other cores are for OBS
	say('R');

	std::vector<int16_t> in;
	std::vector<float> samples;
	std::string last;
	bool skipped = false;
	while (sound.next(in, skipped)) {
		if (skipped)
			say('S');
		samples.resize(in.size());
		for (size_t i = 0; i < in.size(); ++i)
			samples[i] = float(in[i]) / 32768.0f;
		sayEvents(tinyasr_session_push(session, samples.data(), samples.size()), last);
	}
	sayEvents(tinyasr_session_finish(session), last);
	return 0; // leaving frees everything
}

int run(bool dictation)
{
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
#endif
	std::string phrases;
	while (!dictation) {
		const int c = std::getchar();
		if (c == '\n')
			break;
		if (c == EOF || phrases.size() > 100000)
			return 1;
		phrases += char(c);
	}
	if (!goHome()) {
		say('E', "folder");
		return 1;
	}
	static Sound sound; // outlives the thread
	std::thread([]() { sound.read(); }).detach();
	const int code = dictation ? takeDictation(sound) : listenForNames(sound, phrases);
	std::fflush(stdout);
	std::_Exit(code); // the thread may still be waiting for sound
}

} // namespace

int main(int argc, char **argv)
{
	try {
		return run(argc > 1 && std::strcmp(argv[1], "words") == 0);
	} catch (...) {
		return 1;
	}
}

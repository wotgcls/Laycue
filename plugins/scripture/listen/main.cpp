// laycue-listen: turns speech into words for the Bible panel's "Listen for verses". It is a small program of its own, so
// that if a speech recogniser ever fails, OBS and the stream carry on. The panel starts it twice, once for each way of
// listening, and stops it:
//
//   laycue-listen names   Vosk, listening only for the words of Bible references
//   laycue-listen words   sherpa-onnx, taking dictation
//
//   in:  one line of JSON (the phrases to listen for, "names" only), then sound: 16 kHz, one channel, 16-bit, until it
//        is closed
//   out: "R" ready, "P words" the sentence so far, "F words" a finished sentence, "S" it fell behind and left some sound
//        out, "E reason" it can't work
//
// The libraries and voice files are beside this program. It uses no network and keeps no sound.
#include <sherpa-onnx/c-api/c-api.h>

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

Library openSherpa()
{
	return openLibrary(L"words\\sherpa-onnx-c-api.dll");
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

// The library it needs is opened first, so that it is found wherever this folder is.
Library openSherpa()
{
#ifdef __APPLE__
	dlopen("./words/libonnxruntime.dylib", RTLD_NOW | RTLD_GLOBAL);
	return dlopen("./words/libsherpa-onnx-c-api.dylib", RTLD_NOW);
#else
	dlopen("./words/libonnxruntime.so", RTLD_NOW | RTLD_GLOBAL);
	return dlopen("./words/libsherpa-onnx-c-api.so", RTLD_NOW);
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

struct Sherpa {
	decltype(&SherpaOnnxCreateOnlineRecognizer) recognizerNew = nullptr;
	decltype(&SherpaOnnxCreateOnlineStream) streamNew = nullptr;
	decltype(&SherpaOnnxOnlineStreamAcceptWaveform) accept = nullptr;
	decltype(&SherpaOnnxIsOnlineStreamReady) ready = nullptr;
	decltype(&SherpaOnnxDecodeOnlineStream) decode = nullptr;
	decltype(&SherpaOnnxGetOnlineStreamResult) result = nullptr;
	decltype(&SherpaOnnxDestroyOnlineRecognizerResult) resultFree = nullptr;
	decltype(&SherpaOnnxOnlineStreamIsEndpoint) over = nullptr;
	decltype(&SherpaOnnxOnlineStreamReset) reset = nullptr;
	decltype(&SherpaOnnxOnlineStreamInputFinished) finished = nullptr;
};

int takeDictation(Sound &sound)
{
	const Library lib = openSherpa();
	Sherpa sherpa;
	if (!lib || !find(lib, "SherpaOnnxCreateOnlineRecognizer", sherpa.recognizerNew) ||
	    !find(lib, "SherpaOnnxCreateOnlineStream", sherpa.streamNew) ||
	    !find(lib, "SherpaOnnxOnlineStreamAcceptWaveform", sherpa.accept) ||
	    !find(lib, "SherpaOnnxIsOnlineStreamReady", sherpa.ready) ||
	    !find(lib, "SherpaOnnxDecodeOnlineStream", sherpa.decode) ||
	    !find(lib, "SherpaOnnxGetOnlineStreamResult", sherpa.result) ||
	    !find(lib, "SherpaOnnxDestroyOnlineRecognizerResult", sherpa.resultFree) ||
	    !find(lib, "SherpaOnnxOnlineStreamIsEndpoint", sherpa.over) ||
	    !find(lib, "SherpaOnnxOnlineStreamReset", sherpa.reset) ||
	    !find(lib, "SherpaOnnxOnlineStreamInputFinished", sherpa.finished)) {
		say('E', "library");
		return 1;
	}
	SherpaOnnxOnlineRecognizerConfig config = {};
	config.feat_config.sample_rate = int32_t(kSecond);
	config.feat_config.feature_dim = 80;
	config.model_config.transducer.encoder = "words/encoder.onnx";
	config.model_config.transducer.decoder = "words/decoder.onnx";
	config.model_config.transducer.joiner = "words/joiner.onnx";
	config.model_config.tokens = "words/tokens.txt";
	config.model_config.num_threads = 1; // the other cores are for OBS
	config.model_config.provider = "cpu";
	config.decoding_method = "greedy_search";
	config.enable_endpoint = 1;
	config.rule1_min_trailing_silence = 2.4f;
	config.rule2_min_trailing_silence = 1.0f;
	config.rule3_min_utterance_length = 20.0f;
	const SherpaOnnxOnlineRecognizer *recognizer = sherpa.recognizerNew(&config);
	const SherpaOnnxOnlineStream *stream = recognizer ? sherpa.streamNew(recognizer) : nullptr;
	if (!stream) {
		say('E', "voice");
		return 1;
	}
	say('R');

	const auto words = [&]() {
		while (sherpa.ready(recognizer, stream))
			sherpa.decode(recognizer, stream);
		const SherpaOnnxOnlineRecognizerResult *result = sherpa.result(recognizer, stream);
		std::string text = result && result->text ? result->text : "";
		if (result)
			sherpa.resultFree(result);
		for (char &c : text) {
			if (c == '\n' || c == '\r')
				c = ' ';
		}
		return text;
	};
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
		sherpa.accept(stream, int32_t(kSecond), samples.data(), int32_t(samples.size()));
		const std::string text = words();
		if (sherpa.over(recognizer, stream)) {
			if (!text.empty())
				say('F', text);
			last.clear();
			sherpa.reset(recognizer, stream);
		} else {
			sayPartial(text, last);
		}
	}
	samples.assign(kSecond / 2, 0.0f);
	sherpa.accept(stream, int32_t(kSecond), samples.data(), int32_t(samples.size()));
	sherpa.finished(stream);
	const std::string text = words();
	if (!text.empty())
		say('F', text);
	return 0;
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

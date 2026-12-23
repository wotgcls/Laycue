// laycue-listen: turns speech into words for the Bible panel's "Listen for verses". It is a small program of its own, so
// that if the speech recogniser (Vosk) ever fails, OBS and the stream carry on. The panel starts and stops it.
//
//   in:  one line of JSON (the phrases to listen for), then sound: 16 kHz, one channel, 16-bit, until it is closed
//   out: "R" ready, "P words" the sentence so far, "F words" a finished sentence, "E reason" it can't work
//
// Vosk's library and voice files are beside this program. It uses no network and keeps no sound.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <dlfcn.h>
#include <sys/resource.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace {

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

Library openLibrary()
{
	std::vector<wchar_t> home(32768);
	const DWORD n = GetCurrentDirectoryW(DWORD(home.size()), home.data());
	const std::wstring path = std::wstring(home.data(), n) + L"\\libvosk.dll";
	return LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
}

template<typename Fn> bool find(Library lib, const char *name, Fn &fn)
{
	fn = reinterpret_cast<Fn>(reinterpret_cast<void *>(GetProcAddress(lib, name)));
	return fn != nullptr;
}

void beModest()
{
	SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); // OBS always goes first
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

Library openLibrary()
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

void beModest()
{
	setpriority(PRIO_PROCESS, 0, 10); // OBS always goes first
}
#endif

int run()
{
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
#endif
	beModest();
	std::string phrases;
	for (int c = std::getchar(); c != '\n'; c = std::getchar()) {
		if (c == EOF || phrases.size() > 100000)
			return 1;
		phrases += char(c);
	}
	if (!goHome()) {
		say('E', "folder");
		return 1;
	}
	const Library lib = openLibrary();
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
	void *recognizer = model ? vosk.recognizerNew(model, 16000.0f, phrases.c_str()) : nullptr;
	if (!recognizer) {
		say('E', "voice");
		return 1;
	}
	say('R');

	std::vector<char> sound(6400); // a fifth of a second
	std::string last;
	size_t n = 0;
	while ((n = std::fread(sound.data(), 1, sound.size(), stdin)) > 1) {
		const int over = vosk.accept(recognizer, sound.data(), int(n & ~size_t(1)));
		if (over > 0) {
			last.clear();
			const std::string words = wordsIn(vosk.result(recognizer), "text");
			if (!words.empty())
				say('F', words);
		} else if (over == 0) {
			const std::string words = wordsIn(vosk.partial(recognizer), "partial");
			if (words != last && !words.empty())
				say('P', words);
			last = words;
		}
	}
	const std::string words = wordsIn(vosk.finalResult(recognizer), "text");
	if (!words.empty())
		say('F', words);
	return 0; // leaving frees everything
}

} // namespace

int main()
{
	try {
		return run();
	} catch (...) {
		return 1;
	}
}

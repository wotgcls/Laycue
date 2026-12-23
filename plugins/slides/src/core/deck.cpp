#include "core/deck.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace laycue::present {

namespace {

char lower(char c)
{
	return char(std::tolower(static_cast<unsigned char>(c)));
}

bool digit(char c)
{
	return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

uint32_t le(const std::vector<uint8_t> &d, size_t at, int bytes)
{
	uint32_t v = 0;
	for (int i = 0; i < bytes; ++i)
		v |= uint32_t(d[at + size_t(i)]) << (8 * i);
	return v;
}

} // namespace

FileKind kindOf(const std::string &fileName)
{
	const size_t dot = fileName.find_last_of('.');
	if (dot == std::string::npos)
		return FileKind::Other;
	std::string ending = fileName.substr(dot + 1);
	std::transform(ending.begin(), ending.end(), ending.begin(), lower);
	for (const char *e : {"pptx", "ppt", "ppsx", "pps", "pptm", "odp"}) {
		if (ending == e)
			return FileKind::Presentation;
	}
	for (const char *e : {"png", "jpg", "jpeg", "webp", "bmp"}) {
		if (ending == e)
			return FileKind::Picture;
	}
	return FileKind::Other;
}

int slidesInPptx(const std::vector<uint8_t> &file)
{
	// The zip's table of contents sits at its end; its entries name every file inside.
	constexpr size_t kEnd = 22, kEntry = 46;
	if (file.size() < kEnd)
		return 0;
	size_t end = file.size() - kEnd;
	const size_t stop = file.size() > kEnd + 65535 ? file.size() - kEnd - 65535 : 0;
	while (le(file, end, 4) != 0x06054b50) {
		if (end == stop)
			return 0;
		--end;
	}
	const uint32_t entries = le(file, end + 10, 2);
	size_t at = le(file, end + 16, 4);
	std::set<std::string> slides;
	const std::string prefix = "ppt/slides/slide", suffix = ".xml";
	for (uint32_t i = 0; i < entries; ++i) {
		if (at > file.size() || file.size() - at < kEntry || le(file, at, 4) != 0x02014b50)
			break;
		const size_t name = le(file, at + 28, 2), extra = le(file, at + 30, 2), comment = le(file, at + 32, 2);
		if (file.size() - at - kEntry < name)
			break;
		const std::string path(file.begin() + long(at + kEntry), file.begin() + long(at + kEntry + name));
		if (path.size() > prefix.size() + suffix.size() && path.compare(0, prefix.size(), prefix) == 0 &&
		    path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0) {
			const std::string number =
				path.substr(prefix.size(), path.size() - prefix.size() - suffix.size());
			if (std::all_of(number.begin(), number.end(), digit))
				slides.insert(number);
		}
		at += kEntry + name + extra + comment;
	}
	return int(slides.size());
}

bool naturalLess(const std::string &a, const std::string &b)
{
	size_t i = 0, j = 0;
	while (i < a.size() && j < b.size()) {
		if (digit(a[i]) && digit(b[j])) {
			while (i < a.size() && a[i] == '0')
				++i;
			while (j < b.size() && b[j] == '0')
				++j;
			size_t endA = i, endB = j;
			while (endA < a.size() && digit(a[endA]))
				++endA;
			while (endB < b.size() && digit(b[endB]))
				++endB;
			if (endA - i != endB - j)
				return endA - i < endB - j;
			const int order = a.compare(i, endA - i, b, j, endB - j);
			if (order != 0)
				return order < 0;
			i = endA;
			j = endB;
			continue;
		}
		const char x = lower(a[i]), y = lower(b[j]);
		if (x != y)
			return x < y;
		++i;
		++j;
	}
	return a.size() - i < b.size() - j;
}

int stepSlide(int current, int count, int direction)
{
	if (count <= 0)
		return -1;
	if (current < 0)
		return direction < 0 ? count - 1 : 0;
	return std::clamp(current + direction, 0, count - 1);
}

std::string deckId(const std::string &title, const std::vector<std::string> &taken)
{
	std::string id;
	for (const char c : title) {
		const char l = lower(c);
		if ((l >= 'a' && l <= 'z') || digit(l))
			id += l;
		else if (!id.empty() && id.back() != '-')
			id += '-';
	}
	id = id.substr(0, 40);
	while (!id.empty() && id.back() == '-')
		id.pop_back();
	if (id.empty())
		id = "slides";
	std::string out = id;
	for (int n = 2; std::find(taken.begin(), taken.end(), out) != taken.end(); ++n)
		out = id + "-" + std::to_string(n);
	return out;
}

} // namespace laycue::present

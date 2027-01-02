#pragma once

#if __has_include(<utf8.h>)
#include <utf8.h>
#else
#include <utf8cpp/utf8.h>
#endif
#include <iterator>

#include <algorithm>
#include <limits>
#include <locale>
#include <stdexcept>
#include <string>
#include <unordered_map>

// Shared by the standalone and built-in ImGui clients. The cache holds only
// non-ASCII text, and is bounded when descriptions or lists change.
class ofxRemoteUIImGuiSearch {
public:
	void setQuery(const char *query, size_t parameterCount) {
		if (query != rawQuery) {
			rawQuery = query;
			foldedQuery = fold(rawQuery);
			asciiQuery = !hasNonAscii(foldedQuery);
		}
		if (foldedText.size() > parameterCount * 4 + 32) foldedText.clear();
	}

	bool empty() const { return rawQuery.empty(); }

	bool matches(const std::string &text) {
		if (empty()) return true;
		if (asciiQuery && std::search(text.begin(), text.end(), foldedQuery.begin(), foldedQuery.end(),
			[](unsigned char ch, unsigned char lower) { return asciiLower(ch) == lower; }) != text.end()) {
			return true;
		}
		if (!hasNonAscii(text)) return false;
		auto entry = foldedText.find(text);
		if (entry == foldedText.end()) entry = foldedText.emplace(text, fold(text)).first;
		return entry->second.find(foldedQuery) != std::string::npos;
	}

private:
	static unsigned char asciiLower(unsigned char ch) {
		return ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch;
	}

	static bool hasNonAscii(const std::string &text) {
		return std::any_of(text.begin(), text.end(), [](unsigned char ch) { return ch >= 128; });
	}

	static const std::locale &unicodeLocale() {
		static const auto locale = [] {
			for (const char *name : {"", "C.UTF-8", "C.utf8", "en_US.UTF-8"}) {
				try {
					const std::locale candidate(name);
					if (std::tolower(L'\u00C9', candidate) != L'\u00C9') return candidate;
				} catch (const std::runtime_error &) {
					// Locale names vary by platform.
				}
			}
			return std::locale::classic();
		}();
		return locale;
	}

	static std::string fold(const std::string &text) {
		if (hasNonAscii(text)) {
			std::string result;
			result.reserve(text.size());
			auto it = text.begin();
			const auto end = utf8::find_invalid(it, text.end());
			while (it != end) {
				auto codepoint = utf8::next(it, end);
				if (codepoint <= static_cast<uint32_t>((std::numeric_limits<wchar_t>::max)())) {
					codepoint = std::tolower(static_cast<wchar_t>(codepoint), unicodeLocale());
				}
				utf8::append(codepoint, std::back_inserter(result));
			}
			if (!result.empty()) return result;
		}
		std::string result = text;
		std::transform(result.begin(), result.end(), result.begin(), asciiLower);
		return result;
	}

	std::string rawQuery;
	std::string foldedQuery;
	bool asciiQuery = true;
	std::unordered_map<std::string, std::string> foldedText;
};

#pragma once

#include "ofxFontStash.h"
#include <utility>
#include <vector>

// Older ofxFontStash versions still draw through their immediate APIs.
template <typename Font, typename = void>
class ofxRemoteUIFontStashBatch {
public:
	bool queue(Font &, const std::string &, float, float, float, const ofColor &) { return false; }
	bool empty() const { return true; }
	void flush(Font &) {}
};

template <typename Font>
class ofxRemoteUIFontStashBatch<Font, decltype(void(std::declval<Font &>().drawPositionedLines(
	std::declval<const std::vector<typename Font::PositionedLine> &>(), 0.0f)))> {
public:
	bool queue(Font &font, const std::string &text, float size, float x, float baseline, const ofColor &color) {
		// The immediate API converts legacy encodings before drawing.
		if(!utf8::is_valid(text.begin(), text.end())) return false;
		if(text.empty()) return true;
		if(size != fontSize) flush(font);
		fontSize = size;

		if(text.find('\n') == std::string::npos){
			lines.push_back({x, baseline, text, color});
		}else{
			const float lineAdvance = size * font.getLineHeight() * OFX_FONT_STASH_LINE_HEIGHT_MULT;
			const auto split = ofSplitString(text, "\n");
			for(size_t i = 0; i < split.size(); ++i){
				if(!split[i].empty()) lines.push_back({x, baseline + i * lineAdvance, split[i], color});
			}
		}
		return true;
	}

	bool empty() const { return lines.empty(); }

	void flush(Font &font) {
		if(lines.empty()) return;
		font.drawPositionedLines(lines, fontSize);
		lines.clear();
	}

private:
	std::vector<typename Font::PositionedLine> lines;
	float fontSize = 0.0f;
};

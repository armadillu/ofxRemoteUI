#pragma once

#include <iostream>
#include <sstream>

struct OscLog : std::ostringstream {
	explicit OscLog(const char *label) { *this << label << ": "; }
	~OscLog() { std::cerr << str() << '\n'; }
};

using ofLogError = OscLog;
using ofLogWarning = OscLog;
inline std::ostringstream ofLogVerbose(const char *) { return {}; }

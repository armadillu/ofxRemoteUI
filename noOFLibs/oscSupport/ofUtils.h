#pragma once

#include "ofConstants.h"
#include "ofLog.h"
#include "ofStolenUtils.h"

inline std::string ofToHex(uint32_t value) {
	std::ostringstream out;
	out << std::hex << std::setfill('0') << std::setw(8) << value;
	return out.str();
}

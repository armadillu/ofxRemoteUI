#pragma once

#include "ofUtils.h"

// ofxOsc compiles its optional parameter sync methods in the same translation
// units as the sender and receiver. The standalone client only passes messages
// and bundles. Keep the parameter types abstract so they cannot be instantiated.
template<typename T> struct ofParameter;
struct ofAbstractParameter {
	virtual std::string type() const = 0;
	virtual std::string getEscapedName() const = 0;
	virtual std::vector<std::string> getGroupHierarchyNames() const = 0;
	virtual bool isSerializable() const = 0;
	virtual std::string toString() const = 0;
	virtual void fromString(const std::string &) = 0;
	template<typename T> bool isOfType() const { return type() == typeid(ofParameter<T>).name(); }
	template<typename T> ofParameter<T> &cast() { return static_cast<ofParameter<T> &>(*this); }
	template<typename T> const ofParameter<T> &cast() const { return static_cast<const ofParameter<T> &>(*this); }
};

template<typename T> struct ofParameter : ofAbstractParameter {
	virtual operator T() const = 0;
	virtual void operator=(T) = 0;
};

template<> struct ofParameter<void> : ofAbstractParameter {
	virtual void trigger() = 0;
};

struct ofParameterGroup : ofAbstractParameter {
	virtual size_t size() const = 0;
	virtual bool contains(const std::string &) const = 0;
	virtual ofAbstractParameter &get(const std::string &) = 0;
	virtual const ofAbstractParameter &operator[](size_t) const = 0;
};

inline std::vector<std::string> ofSplitString(const std::string &text, const std::string &delimiter, bool ignoreEmpty) {
	std::vector<std::string> parts;
	std::istringstream input(text);
	std::string part;
	while (std::getline(input, part, delimiter.at(0))) {
		if (!ignoreEmpty || !part.empty()) parts.push_back(part);
	}
	return parts;
}

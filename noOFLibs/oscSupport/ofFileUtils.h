#pragma once

#include <string>

class ofBuffer {
public:
	ofBuffer() = default;
	ofBuffer(const char *data, size_t size) : bytes(data, size) {}
	void set(const char *data, size_t size) { bytes.assign(data, size); }
	const char *getData() const { return bytes.data(); }
	size_t size() const { return bytes.size(); }

private:
	std::string bytes;
};

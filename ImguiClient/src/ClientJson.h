#pragma once

#include <fstream>
#include <nlohmann/json.hpp>

using Json = nlohmann::json;

inline Json readJson(const std::string &path) {
	std::ifstream input(path);
	return Json::parse(input);
}

inline bool saveJson(const std::string &path, const Json &json) {
	std::ofstream out(path);
	out << json.dump(2) << '\n';
	out.close();
	return bool(out);
}

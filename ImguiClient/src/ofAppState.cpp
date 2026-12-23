#include "ofApp.h"
#include "ofAppImGuiHelpers.h"
#include <GLFW/glfw3.h>
#include "imgui.h"
#include "ofxXmlSettings.h"
#include "ClientPaths.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

using namespace ofAppImGuiHelpers;
std::string ofApp::bindingServer() const { return host + ":" + ofToString(port); }
void ofApp::updateLocalHostAddress() {
	std::string subnetMask;
	localHostAddress = client.getMyIP("", subnetMask);
}

void ofApp::toggleAllGroups() {
	if (!client.isReadyToSend()) return;
	auto &collapsed = collapsedGroupsByServer[bindingServer()];
	std::unordered_set<std::string> groups;
	for (const auto &name : client.getAllParamNamesList()) {
		const auto param = client.getParamForName(name);
		if (param.type == REMOTEUI_PARAM_SPACER) groups.insert(param.group);
	}
	if (groups.empty()) return;
	const bool collapse = std::any_of(groups.begin(), groups.end(), [&](const std::string &group) { return collapsed.count(group) == 0; });
	const float now = ofGetElapsedTimef();
	for (const auto &group : groups) {
		const bool wasCollapsed = collapsed.count(group) != 0;
		if (wasCollapsed == collapse) continue;
		if (collapse) collapsed.insert(group); else collapsed.erase(group);
		groupToggleTimes[group] = now;
	}
	saveCollapsedGroups();
}

void ofApp::blinkBoundParameters(bool midi) {
	blinkingBoundParams.clear();
	for (const auto &binding : controllers.bindings) {
		const bool matchesKind = midi ? binding.kind.compare(0, 5, "MIDI ") == 0 : binding.kind.compare(0, 9, "Joystick ") == 0;
		if (matchesKind && binding.server == bindingServer() && client.paramExistsForName(binding.param)) blinkingBoundParams.insert(binding.param);
	}
	boundBlinkUntil = blinkingBoundParams.empty() ? 0.f : ofGetElapsedTimef() + boundBlinkDurationSeconds();
}

void ofApp::applyControllerInput(const std::string &name, const ControllerBindings::Input &event) {
	if (!client.isReadyToSend() || !client.paramExistsForName(name)) return;
	RemoteUIParam p = client.getParamForName(name);
	const float value = ofClamp(event.value, 0.f, 1.f);
	if (event.button) {
		if (p.type != REMOTEUI_PARAM_BOOL) return;
		if (controllers.toggleButtons) { if (value == 0) return; p.boolVal = !p.boolVal; }
		else p.boolVal = value > 0.5f;
	} else {
		switch (p.type) {
			case REMOTEUI_PARAM_BOOL: p.boolVal = value > 0.5f; break;
			case REMOTEUI_PARAM_FLOAT: p.floatVal = p.minFloat + (p.maxFloat - p.minFloat) * value; break;
			case REMOTEUI_PARAM_INT: case REMOTEUI_PARAM_ENUM: p.intVal = (int)std::round(p.minInt + (p.maxInt - p.minInt) * value); break;
			case REMOTEUI_PARAM_COLOR: {
				if (controllers.colorControlsAlpha) p.alphaVal = (unsigned char)std::round(value * 255.f);
				else { float h, s, v, r, g, b; ImGui::ColorConvertRGBtoHSV(p.redVal / 255.f, p.greenVal / 255.f, p.blueVal / 255.f, h, s, v); ImGui::ColorConvertHSVtoRGB(value, s, v, r, g, b); p.redVal = (unsigned char)(r * 255); p.greenVal = (unsigned char)(g * 255); p.blueVal = (unsigned char)(b * 255); }
				break;
			}
			default: return;
		}
	}
	invalidateView();
	sendParameterValue(name, p);
}

void ofApp::recordEdit(Edit edit) {
	if (edit.empty()) return;
	redoStack.clear();
	if (undoStack.size() == historyLimit) undoStack.pop_front();
	undoStack.push_back(std::move(edit));
}

void ofApp::sendEditedParam(const std::string &name, const RemoteUIParam &param) {
	const auto before = client.getParamForName(name);
	if (!sameParameterValue(before, param)) {
		const bool dragging = ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
			(param.type == REMOTEUI_PARAM_FLOAT || param.type == REMOTEUI_PARAM_INT || param.type == REMOTEUI_PARAM_COLOR);
		if (dragging) {
			if (dragEdit && dragEdit->name == name && sameParameterValue(dragEdit->after, before))
				dragEdit->after = param;
			else dragEdit = Change{name, before, param};
		} else {
			recordEdit({{name, before, param}});
		}
	}
	sendParameterValue(name, param);
}

bool ofApp::canReplay() {
	return client.isReadyToSend() && receivedFullSync && !client.isSyncingParameters() &&
		!presetReplyPending && !continuousRefresh && !ImGui::GetIO().WantTextInput && !dragEdit;
}

static bool matchesHistoryValue(const RemoteUIParam &current, const RemoteUIParam &expected) {
	return current.type == expected.type && current.isEqualTo(expected) &&
		(current.type != REMOTEUI_PARAM_ENUM || current.enumList == expected.enumList);
}

void ofApp::drawParameterHistoryItem(const std::string &name, const RemoteUIParam &current, bool redo) {
	auto &stack = redo ? redoStack : undoStack;
	const char *label = redo ? "Redo this parameter" : "Undo this parameter";
	// Search only while the menu is open. A grouped edit keeps its other changes in place.
	for (size_t i = stack.size(); i > 0; --i) {
		auto &edit = stack[i - 1];
		auto match = std::find_if(edit.begin(), edit.end(), [&](const Change &change) { return change.name == name; });
		if (match == edit.end()) continue;
		const bool matches = matchesHistoryValue(current, redo ? match->before : match->after);
		if (ImGui::MenuItem(label, nullptr, false, matches && canReplay())) {
			Edit single{*match};
			edit.erase(match);
			if (edit.empty()) stack.erase(stack.begin() + (i - 1));
			applyHistoryEdit(redo, std::move(single));
		} else if (!matches && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("The current value no longer matches this edit.");
		}
		return;
	}
	ImGui::MenuItem(label, nullptr, false, false);
}

void ofApp::replayEdit(bool redo) {
	auto &from = redo ? redoStack : undoStack;
	if (!canReplay() || from.empty()) return;
	Edit edit = std::move(from.back());
	from.pop_back();
	applyHistoryEdit(redo, std::move(edit));
}

void ofApp::applyHistoryEdit(bool redo, Edit edit) {
	auto &to = redo ? undoStack : redoStack;
	Edit applied;
	for (const auto &change : edit) {
		if (!client.paramExistsForName(change.name)) continue;
		auto current = client.getParamForName(change.name);
		const auto &expected = redo ? change.before : change.after;
		const auto &target = redo ? change.after : change.before;
		// Avoid overwriting a newer value or a redefined control.
		if (!matchesHistoryValue(current, expected) || !copyParameterValue(current, target)) continue;
		sendParameterValue(change.name, current);
		applied.push_back(change);
		diffParams.erase(change.name);
	}
	appendLog(std::string(redo ? "Redo" : "Undo") + " sent " + ofToString(applied.size()) +
		" changes, skipped " + ofToString(edit.size() - applied.size()));
	if (!applied.empty()) {
		if (to.size() == historyLimit) to.pop_front();
		to.push_back(std::move(applied));
	}
	invalidateView();
}

void ofApp::useSlot(int index) {
	auto &slot = slotsByServer[bindingServer()][index];
	const std::string label = "Slot " + ofToString(index + 1);
	if (slot.params.empty()) {
		for (const auto &name : client.getAllParamNamesList()) {
			const auto param = client.getParamForName(name);
			if (param.type != REMOTEUI_PARAM_SPACER) slot.params.emplace_back(name, param);
		}
		// Use the same encoding as Copy Parameter Values while the captured values are current.
		slot.clipboardText = client.getValuesAsString();
		appendLog(label + " captured " + ofToString(slot.params.size()) + " parameters");
		return;
	}

	diffParams.clear();
	missingPresetParams.clear();
	missingPresetWarningUntil = 0.f;
	Edit edit;
	int skipped = 0;
	for (const auto &[name, saved] : slot.params) {
		if (!client.paramExistsForName(name)) {
			++skipped;
			continue;
		}
		// Keep the current server's metadata and reject values it no longer accepts.
		auto current = client.getParamForName(name);
		if (current.type != saved.type ||
			(saved.type == REMOTEUI_PARAM_FLOAT && (saved.floatVal < current.minFloat || saved.floatVal > current.maxFloat)) ||
			((saved.type == REMOTEUI_PARAM_INT || saved.type == REMOTEUI_PARAM_ENUM) &&
				(saved.intVal < current.minInt || saved.intVal > current.maxInt)) ||
			(saved.type == REMOTEUI_PARAM_ENUM && saved.enumList != current.enumList)) {
			++skipped;
			continue;
		}
		if (sameParameterValue(current, saved)) continue;
		const auto before = current;
		if (!copyParameterValue(current, saved)) {
			++skipped;
			continue;
		}
		edit.push_back({name, before, current});
		sendParameterValue(name, current);
		if (highlightPresetDiff) diffParams.insert(name);
	}
	diffHighlightUntil = diffParams.empty() ? 0.f : ofGetElapsedTimef() + presetDiffHighlightDurationSeconds();
	appendLog(label + " sent " + ofToString(edit.size()) + " changes, skipped " + ofToString(skipped));
	recordEdit(std::move(edit));
}

void ofApp::beginRemoteEdit(const std::string &group) {
	previousParams.clear();
	for (const auto &name : client.getAllParamNamesList()) {
		const auto param = client.getParamForName(name);
		if (param.type != REMOTEUI_PARAM_SPACER && (group.empty() || param.group == group))
			previousParams.emplace(name, param);
	}
	diffParams.clear();
	presetReplyPending = true;
}

void ofApp::restoreValues(bool defaults) {
	beginRemoteEdit();
	selectedPreset.clear();
	groupPresetSelection.clear();
	if (defaults) client.restoreAllParamsToDefaultValues();
	else client.restoreAllParamsToInitialXML();
}

void ofApp::captureChangeBaseline() {
	changeBaseline.clear();
	for (const auto &name : client.getAllParamNamesList()) {
		const auto param = client.getParamForName(name);
		if (param.type != REMOTEUI_PARAM_SPACER) changeBaseline.emplace(name, param);
	}
	changedSinceLoad.clear();
}

void ofApp::updateChangedParameter(const std::string &name) {
	const auto baseline = changeBaseline.find(name);
	if (baseline != changeBaseline.end() && client.paramExistsForName(name) &&
		!sameParameterValue(client.getParamForName(name), baseline->second)) changedSinceLoad.insert(name);
	else changedSinceLoad.erase(name);
}

void ofApp::applyPreset(const std::string &name) { missingPresetParams.clear(); missingPresetWarningUntil = 0.f; beginRemoteEdit(); selectedPreset = name; groupPresetSelection.clear(); client.setPreset(name); }
void ofApp::applyGroupPreset(const std::string &name, const std::string &group) { missingPresetParams.clear(); missingPresetWarningUntil = 0.f; beginRemoteEdit(group); selectedPreset.clear(); groupPresetSelection[group] = name; client.setGroupPreset(name, group); }
void ofApp::applyClipboardValues(const std::string &values, bool highlightChanges) {
	std::unordered_map<std::string, RemoteUIParam> before;
	for (const auto &name : client.getAllParamNamesList()) before.emplace(name, client.getParamForName(name));
	client.setValuesFromString(values);
	Edit edit;
	if (highlightChanges) diffParams.clear();
	for (const auto &entry : before) if (entry.second.type != REMOTEUI_PARAM_SPACER && client.paramExistsForName(entry.first)) {
		const auto current = client.getParamForName(entry.first);
		if (!sameParameterValue(current, entry.second)) {
			edit.push_back({entry.first, entry.second, current});
			updateChangedParameter(entry.first);
			groupPresetSelection[current.group].clear(); selectedPreset.clear();
			if (highlightChanges && highlightPresetDiff) diffParams.insert(entry.first);
		}
	}
	recordEdit(std::move(edit));
	if (highlightChanges) diffHighlightUntil = diffParams.empty() ? 0.f : ofGetElapsedTimef() + presetDiffHighlightDurationSeconds();
	else appendLog("Applied values from clipboard");
}
void ofApp::selectNeighbor(const Neighbor &n) { host = n.IP; port = n.port; connectTo(host, port); }
bool ofApp::isLocalHost(const std::string &ip) const {
	if (ip == "localhost" || ip == "::1" || ip.compare(0, 4, "127.") == 0) return true;
	return !localHostAddress.empty() && ip == localHostAddress;
}
void ofApp::setAlwaysOnTop(bool enabled) {
	gui.setFloating(enabled);
}
void ofApp::applyWindowOpacity() {
	if (auto window = ofGetWindowPtr()) {
		if (auto *glfwWindow = static_cast<GLFWwindow *>(window->getWindowContext())) glfwSetWindowOpacity(glfwWindow, windowOpacity);
	}
}
void ofApp::queuePresetFile(const std::string &path) {
	if (receivedFullSync && client.isReadyToSend()) importPresetFile(path);
	else { pendingPresetFiles.push_back(path); appendLog("Preset waiting for server sync: " + path); }
}
void ofApp::choosePresetFile() {
	auto result = ofSystemLoadDialog("Load RemoteUI preset", false, ofToDataPath("", true));
	if (result.bSuccess) queuePresetFile(result.getPath());
}
void ofApp::chooseControllerBindingsFile() {
	auto result = ofSystemLoadDialog("Import controller bindings");
	if (result.bSuccess) importControllerBindings(result.getPath());
}
void ofApp::importControllerBindings(const std::string &path) {
	std::string error;
	if (!controllers.importFile(path, error)) {
		appendLog("Could not import controller bindings: " + error);
		return;
	}
	appendLog("Imported " + ofToString(controllers.bindings.size()) + " controller binding(s) from " + ofFilePath::getFileName(path));
}
void ofApp::exportControllerBindingsFile() {
	auto result = ofSystemSaveDialog("controller-bindings.ctrlBind", "Export controller bindings for all servers");
	if (!result.bSuccess) return;
	std::string path = result.getPath();
	if (ofToLower(ofFilePath::getFileExt(path)) != "ctrlbind") path += ".ctrlBind";
	std::string error;
	size_t exportedCount = 0;
	if (!controllers.exportFile(path, bindingServerFilter, bindingSearchBuffer, exportedCount, error)) {
		appendLog("Could not export controller bindings: " + error);
		return;
	}
	appendLog("Exported " + ofToString(exportedCount) + " controller binding(s) to " + ofFilePath::getFileName(path));
}
void ofApp::importPresetFile(const std::string &path) {
	ofxXmlSettings xml;
	if (!xml.load(path)) { appendLog("Could not open preset " + path); return; }
	std::string values;
	std::unordered_set<std::string> presetNames;
	if (xml.pushTag("OFX_REMOTE_UI")) {
		const int version = xml.getValue("OFX_REMOTE_UI_V", -1);
		if (version == 2 && xml.pushTag("OFX_REMOTE_UI_PARAMS")) {
			for (int i = 0; i < xml.getNumTags("P"); ++i) {
				const std::string type = xml.getAttribute("P", "type", "", i);
				const std::string name = xml.getAttribute("P", "name", "", i);
				const bool disabled = xml.getAttribute("P", "disabled", 0, i) != 0;
				if (name.empty() || disabled) continue;
				presetNames.insert(name);
				if (type == "bool") values += name + "=" + (xml.getValue("P", 0, i) ? "1\n" : "0\n");
				else if (type == "float") values += name + "=" + ofToString(xml.getValue("P", 0.0f, i)) + "\n";
				else if (type == "int" || type == "enum") values += name + "=" + ofToString(xml.getValue("P", 0, i)) + "\n";
				else if (type == "string") values += name + "=" + xml.getValue("P", std::string(), i) + "\n";
				else if (type == "color") {
					values += name + "=" + ofToString(xml.getAttribute("P", "c0.red", 0, i)) + " " + ofToString(xml.getAttribute("P", "c1.green", 0, i)) + " " + ofToString(xml.getAttribute("P", "c2.blue", 0, i)) + " " + ofToString(xml.getAttribute("P", "c3.alpha", 255, i)) + "\n";
				}
			}
			xml.popTag();
		}
		xml.popTag();
	}
	if (values.empty()) { appendLog("Preset has no compatible v2 parameter values: " + path); return; }
	missingPresetParams.clear();
	for (const auto &name : client.getAllParamNamesList()) {
		if (client.getParamForName(name).type != REMOTEUI_PARAM_SPACER && !presetNames.count(name)) missingPresetParams.insert(name);
	}
	missingPresetWarningUntil = missingPresetParams.empty() ? 0.f : ofGetElapsedTimef() + 5.f;
	applyClipboardValues(values, true);
	appendLog("Loaded preset " + ofFilePath::getFileName(path));
}
void ofApp::saveCollapsedGroups() const {
	ofJson saved = ofJson::object();
	for (const auto &entry : collapsedGroupsByServer) {
		if (entry.second.empty()) continue;
		std::vector<std::string> groups(entry.second.begin(), entry.second.end());
		std::sort(groups.begin(), groups.end());
		saved[entry.first] = groups;
	}
	if (!ofSavePrettyJson(ClientPaths::settingsFile("collapsed-groups.json"), saved))
		ofLogWarning("ofxRemoteUIClient") << "Could not save collapsed groups";
}

void ofApp::loadCollapsedGroups() {
	const auto path = ClientPaths::existingSettingsFile("collapsed-groups.json");
	if (!ofFile::doesFileExist(path, false)) return;
	try {
		const auto saved = ofLoadJson(path);
		if (!saved.is_object()) throw std::runtime_error("expected an object");
		for (auto it = saved.begin(); it != saved.end(); ++it) {
			if (!it.value().is_array()) continue;
			for (const auto &group : it.value()) if (group.is_string()) collapsedGroupsByServer[it.key()].insert(group.get<std::string>());
		}
	} catch (const std::exception &e) {
		ofLogWarning("ofxRemoteUIClient") << "Could not load collapsed groups: " << e.what();
	}
}

void ofApp::savePreferences() const {
	std::ofstream out(ClientPaths::settingsFile("remoteui-imgui-client.ini"));
	if (!out) return;
	// Keep the retired discovery and filter slots for compatibility with existing settings.
	out << host << '\n' << port << '\n' << true << '\n' << autoConnectToNewServers << '\n' << onlyAutoConnectToLocalHost << '\n' << continuousRefresh << '\n' << false << '\n' << alwaysOnTop << '\n' << autoScrollLog << '\n' << controllers.toggleButtons << '\n' << controllers.colorControlsAlpha << '\n' << highlightPresetDiff << '\n' << rowHeight << '\n' << windowColor[0] << ' ' << windowColor[1] << ' ' << windowColor[2] << '\n';
	out << columnBaseWidth << '\n';
	if (!lastConnectedHost.empty()) {
		out << "lastConnectedServer=" << std::quoted(lastConnectedHost) << ' ' << lastConnectedPort << '\n';
	}
	out << "highlightChangesSinceLoad=" << (highlightChangesSinceLoad ? 1 : 0) << '\n';
	out << "colorParamsUseHsv=" << (colorParamsUseHsv ? 1 : 0) << '\n';
	out << "windowOpacity=" << windowOpacity << '\n';
	out << "scrollWheelGain=" << scrollWheelGain << '\n';
	if (controllers.preferSdlJoystick.has_value()) {
		out << "joystickBackend=" << (*controllers.preferSdlJoystick ? "SDL" : "GLFW") << '\n';
	}
	if (auto window = ofGetWindowPtr()) {
		int x = 0, y = 0, width = 0, height = 0;
		auto *glfwWindow = static_cast<GLFWwindow *>(window->getWindowContext());
		if (glfwWindow) {
			glfwGetWindowPos(glfwWindow, &x, &y);
			glfwGetWindowSize(glfwWindow, &width, &height);
			out << "windowWidth=" << width << '\n' << "windowHeight=" << height << '\n'
				<< "windowX=" << x << '\n' << "windowY=" << y << '\n';
		}
	}
}
void ofApp::loadPreferences() {
	std::ifstream in(ClientPaths::existingSettingsFile("remoteui-imgui-client.ini"));
	if (!in) return;
	std::getline(in, host);
	bool retiredDiscovery = false;
	bool retiredChangedFilter = false;
	in >> port >> retiredDiscovery >> autoConnectToNewServers >> onlyAutoConnectToLocalHost >> continuousRefresh >> retiredChangedFilter >> alwaysOnTop >> autoScrollLog;
	in >> controllers.toggleButtons >> controllers.colorControlsAlpha >> highlightPresetDiff >> rowHeight >> windowColor[0] >> windowColor[1] >> windowColor[2];
	float savedColumnWidth;
	if (in >> savedColumnWidth) columnBaseWidth = ofClamp(savedColumnWidth, 220.f, 500.f);
	std::string option;
	while (std::getline(in, option)) {
		if (option == "highlightChangesSinceLoad=1") highlightChangesSinceLoad = true;
		else if (option == "highlightChangesSinceLoad=0") highlightChangesSinceLoad = false;
		else if (option == "colorParamsUseHsv=1") colorParamsUseHsv = true;
		else if (option == "colorParamsUseHsv=0") colorParamsUseHsv = false;
		else if (option == "joystickBackend=SDL") controllers.preferSdlJoystick = true;
		else if (option == "joystickBackend=GLFW") controllers.preferSdlJoystick = false;
		else if (option.starts_with("lastConnectedServer=")) {
			std::istringstream value(option.substr(sizeof("lastConnectedServer=") - 1));
			std::string savedHost;
			int savedPort;
			if (value >> std::quoted(savedHost) >> savedPort && !savedHost.empty() && savedPort >= 1000 && savedPort <= 65534) {
				lastConnectedHost = std::move(savedHost);
				lastConnectedPort = savedPort;
			}
		}
		else if (option.rfind("windowOpacity=", 0) == 0) {
			float savedOpacity;
			std::istringstream value(option.substr(14));
			if (value >> savedOpacity && std::isfinite(savedOpacity)) windowOpacity = ofClamp(savedOpacity, .2f, 1.f);
		}
		else if (option.rfind("scrollWheelGain=", 0) == 0) {
			float savedGain;
			std::istringstream value(option.substr(16));
			if (value >> savedGain && std::isfinite(savedGain)) scrollWheelGain = ofClamp(savedGain, .1f, 10.f);
		}
	}
	if (host.empty()) host = "127.0.0.1";
	std::strncpy(hostBuffer, host.c_str(), sizeof(hostBuffer) - 1);
	setAlwaysOnTop(alwaysOnTop);
}

void ofApp::dragEvent(ofDragInfo dragInfo) {
	for (const auto &path : dragInfo.files) {
		if (ofToLower(ofFilePath::getFileExt(path)) == "ctrlbind") importControllerBindings(path);
		else queuePresetFile(path);
	}
}

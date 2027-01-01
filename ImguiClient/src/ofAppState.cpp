#include "ofApp.h"
#include "ofAppImGuiHelpers.h"
#include <GLFW/glfw3.h>
#include "imgui.h"
#include "ofxXmlSettings.h"
#include "ClientPaths.h"
#include "uriencode.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

using namespace ofAppImGuiHelpers;
static constexpr double remixSendInterval = 1.0 / 60.0;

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
		if (matchesKind && binding.server == bindingServer() && !binding.target.remixFader && client.paramExistsForName(binding.target.name))
			blinkingBoundParams.insert(binding.target.name);
	}
	boundBlinkUntil = blinkingBoundParams.empty() ? 0.f : ofGetElapsedTimef() + boundBlinkDurationSeconds();
}

void ofApp::updateControllers(float dt) {
	const bool remixEnabled = hasRemixPair() && !remixDrag && canApplySlotValues();
	if (!remixEnabled) {
		pendingRemixPosition.reset();
		if (controllers.learning && controllers.learning->remixFader) controllers.learning.reset();
	}
	controllers.update(dt, bindingServer(), [&](const ControllerBindings::Target &target, const ControllerBindings::Input &event) {
		if (!target.remixFader) applyControllerInput(target.name, event);
		else if (remixEnabled && !event.button && std::isfinite(event.value)) pendingRemixPosition = ofClamp(event.value, 0.f, 1.f);
	}, [&](const ControllerBindings::Target &target, const ControllerBindings::Input &event) {
		if (target.remixFader) return remixEnabled && !event.button;
		return client.isReadyToSend() && client.paramExistsForName(target.name) &&
			(!event.button || client.getParamForName(target.name).type == REMOTEUI_PARAM_BOOL);
	});

	// A burst of controller samples needs only one pass over the full parameter list.
	if (!pendingRemixPosition) return;
	const double now = ImGui::GetTime();
	if (now < nextControllerRemixSend) return;
	remixPosition = *pendingRemixPosition;
	pendingRemixPosition.reset();
	nextControllerRemixSend = now + remixSendInterval;
	applyRemix();
	invalidateView();
}

void ofApp::applyControllerInput(const std::string &name, const ControllerBindings::Input &event) {
	if (isTimelinePlaying(name)) return;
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
	if (isTimelinePlaying(name)) stopTimeline(name);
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

bool ofApp::canApplySlotValues() {
	return client.isReadyToSend() && receivedFullSync && !client.isSyncingParameters() &&
		!presetReplyPending && !continuousRefresh && !ImGui::GetIO().WantTextInput && !dragEdit;
}

bool ofApp::canReplay() {
	return !remixDrag && canApplySlotValues();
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
		stopTimeline(change.name);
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

std::string ofApp::slotServer() const {
	return (slotServerIP.empty() ? host : slotServerIP) + ":" + ofToString(port);
}

std::array<bool, ofApp::slotCount> ofApp::recallableSlots() {
	std::array<bool, slotCount> enabled{};
	if (!canReplay()) return enabled;
	const auto it = slotsByServer.find(slotServer());
	if (it != slotsByServer.end()) {
		for (int i = 0; i < slotCount; ++i) enabled[i] = !it->second[i].params.empty();
	}
	return enabled;
}

static bool acceptsSlotValue(const RemoteUIParam &current, const RemoteUIParam &saved) {
	if (current.type != saved.type) return false;
	if (saved.type == REMOTEUI_PARAM_FLOAT)
		return std::isfinite(saved.floatVal) && saved.floatVal >= current.minFloat && saved.floatVal <= current.maxFloat;
	if (saved.type == REMOTEUI_PARAM_ENUM && saved.enumList != current.enumList) return false;
	if (saved.type == REMOTEUI_PARAM_INT || saved.type == REMOTEUI_PARAM_ENUM)
		return saved.intVal >= current.minInt && saved.intVal <= current.maxInt;
	return saved.type != REMOTEUI_PARAM_SPACER;
}

void ofApp::captureSlot(int index) {
	Snapshot snapshot;
	for (const auto &name : client.getAllParamNamesList()) {
		const auto param = client.getParamForName(name);
		if (param.type == REMOTEUI_PARAM_SPACER) continue;
		snapshot.byName.emplace(name, snapshot.params.size());
		snapshot.params.emplace_back(name, param);
	}
	if (snapshot.params.empty()) return;
	// Keep the clipboard representation in sync with the captured values.
	snapshot.clipboardText = client.getValuesAsString();
	auto &slot = slotsByServer[slotServer()][index];
	const bool updating = !slot.params.empty();
	if (index == remixLeft || index == remixRight) pendingRemixPosition.reset();
	slot = std::move(snapshot);
	slotsDirty = true;
	appendLog("Slot " + ofToString(index + 1) + (updating ? " updated with " : " captured ") +
		ofToString(slot.params.size()) + " parameters");
}

void ofApp::useSlot(int index) {
	const auto &slot = slotsByServer[slotServer()][index];
	if (slot.params.empty()) {
		captureSlot(index);
		return;
	}

	const std::string label = "Slot " + ofToString(index + 1);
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
		if (!acceptsSlotValue(current, saved)) {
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
		stopTimeline(name);
		sendParameterValue(name, current);
		if (highlightPresetDiff) diffParams.insert(name);
	}
	diffHighlightUntil = diffParams.empty() ? 0.f : ofGetElapsedTimef() + presetDiffHighlightDurationSeconds();
	appendLog(label + " sent " + ofToString(edit.size()) + " changes, skipped " + ofToString(skipped));
	recordEdit(std::move(edit));
}

static void mixParameter(RemoteUIParam &target, const RemoteUIParam &a, const RemoteUIParam &b, double t) {
	const auto mix = [t](double left, double right) { return left * (1.0 - t) + right * t; };
	switch (target.type) {
		case REMOTEUI_PARAM_FLOAT: target.floatVal = static_cast<float>(mix(a.floatVal, b.floatVal)); break;
		case REMOTEUI_PARAM_INT: target.intVal = static_cast<int>(std::round(mix(a.intVal, b.intVal))); break;
		case REMOTEUI_PARAM_COLOR:
			target.redVal = std::round(mix(a.redVal, b.redVal));
			target.greenVal = std::round(mix(a.greenVal, b.greenVal));
			target.blueVal = std::round(mix(a.blueVal, b.blueVal));
			target.alphaVal = std::round(mix(a.alphaVal, b.alphaVal));
			break;
		default: copyParameterValue(target, t < .5 ? a : b); break;
	}
}

bool ofApp::hasRemixPair() const {
	if (remixLeft < 0 || remixRight < 0 || remixLeft == remixRight) return false;
	const auto it = slotsByServer.find(slotServer());
	return it != slotsByServer.end() && !it->second[remixLeft].params.empty() && !it->second[remixRight].params.empty();
}

void ofApp::assignRemixSlot(int slot, bool right) {
	int &input = right ? remixRight : remixLeft;
	int &other = right ? remixLeft : remixRight;
	if (slot == input) return;
	if (slot >= 0 && slot == other) std::swap(input, other);
	else input = slot;
	pendingRemixPosition.reset();
}

void ofApp::applyRemix() {
	const auto &slots = slotsByServer.at(slotServer());
	const auto &left = slots[remixLeft].params;
	const auto &right = slots[remixRight];
	size_t skipped = left.size() + right.params.size();
	for (size_t i = 0; i < left.size(); ++i) {
		const auto &[name, a] = left[i];
		const auto match = right.byName.find(name);
		if (match == right.byName.end()) continue;
		--skipped; // The same name in both slots counts once.
		if (!client.paramExistsForName(name)) continue;
		const auto &b = right.params[match->second].second;
		const auto before = client.getParamForName(name);
		if (!acceptsSlotValue(before, a) || !acceptsSlotValue(before, b)) continue;
		--skipped;
		auto after = before;
		mixParameter(after, a, b, remixPosition);
		if (sameParameterValue(before, after)) continue;
		if (remixDrag) {
			auto &change = remixDrag->changes[i];
			if (!change) change = Change{name, before, after};
			else change->after = after;
		}
		stopTimeline(name);
		sendParameterValue(name, after);
		diffParams.erase(name);
	}
	if (remixDrag) remixDrag->skipped = skipped;
}

void ofApp::updateRemix(bool released) {
	if (!remixDrag) {
		pendingRemixPosition.reset();
		remixDrag.emplace();
		remixDrag->changes.resize(slotsByServer.at(slotServer())[remixLeft].params.size());
	}
	auto &drag = *remixDrag;
	const double now = ImGui::GetTime();
	if (remixPosition != drag.sentPosition && (released || now >= drag.nextSend)) {
		drag.sentPosition = remixPosition;
		drag.nextSend = now + remixSendInterval;
		applyRemix();
	}
	if (released) finishRemix();
}

void ofApp::finishRemix() {
	if (!remixDrag) return;
	Edit edit;
	for (auto &change : remixDrag->changes) {
		if (change && !sameParameterValue(change->before, change->after))
			edit.push_back(std::move(*change));
	}
	appendLog("Remix slot " + ofToString(remixLeft + 1) + " → " + ofToString(remixRight + 1) + " at " +
		ofToString(remixDrag->sentPosition, 3) + " changed " + ofToString(edit.size()) +
		" parameters, skipped " + ofToString(remixDrag->skipped));
	recordEdit(std::move(edit));
	remixDrag.reset();
}

void ofApp::beginRemoteEdit(const std::string &group) {
	previousParams.clear();
	for (const auto &name : client.getAllParamNamesList()) {
		const auto param = client.getParamForName(name);
		if (param.type != REMOTEUI_PARAM_SPACER && (group.empty() || param.group == group)) {
			stopTimeline(name);
			previousParams.emplace(name, param);
		}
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
	std::istringstream lines(values);
	for (std::string line; std::getline(lines, line);) {
		const auto separator = line.find('=');
		if (separator == std::string::npos) continue;
		const auto name = line.substr(0, separator);
		if (client.paramExistsForName(name)) stopTimeline(name);
		else stopTimeline(UriDecode(name));
	}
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

namespace {
constexpr int timelineFormatVersion = 2;
constexpr char timelineFile[] = "float-timelines.json";

ofJson encodeTimeline(const FloatTimeline &timeline) {
	ofJson keys = ofJson::array();
	for (const auto &key : timeline.keys) {
		const char *mode = "linear";
		if (key.interpolation == FloatTimeline::Interpolation::Hold) mode = "hold";
		if (key.interpolation == FloatTimeline::Interpolation::Bezier) mode = "bezier";
		keys.push_back({{"time", key.time}, {"value", key.value}, {"interpolation", mode},
			{"linked", key.linked}, {"incoming", {key.incoming.time, key.incoming.value}},
			{"outgoing", {key.outgoing.time, key.outgoing.value}}});
	}
	return {{"duration", timeline.duration}, {"loop", timeline.loop}, {"keys", std::move(keys)}};
}

FloatTimeline decodeTimeline(const ofJson &json, int version) {
	FloatTimeline timeline;
	timeline.duration = json.at("duration").get<double>();
	timeline.loop = json.at("loop").get<bool>();
	const auto &keys = json.at("keys");
	if (!keys.is_array() || keys.size() > FloatTimeline::maximumKeys)
		throw std::runtime_error("Invalid timeline keyframe list");
	for (const auto &entry : keys) {
		auto &key = timeline.keys.emplace_back();
		key.time = entry.at("time").get<double>();
		key.value = entry.at("value").get<double>();
		const auto mode = entry.at("interpolation").get<std::string>();
		if (mode == "hold") key.interpolation = FloatTimeline::Interpolation::Hold;
		else if (mode == "bezier") key.interpolation = FloatTimeline::Interpolation::Bezier;
		else if (mode != "linear") throw std::runtime_error("Unknown keyframe interpolation");
		if (version == timelineFormatVersion) {
			key.linked = entry.at("linked").get<bool>();
			const auto &incoming = entry.at("incoming"), &outgoing = entry.at("outgoing");
			key.incoming = {incoming.at(0).get<double>(), incoming.at(1).get<double>()};
			key.outgoing = {outgoing.at(0).get<double>(), outgoing.at(1).get<double>()};
		}
	}
	if (version == 1 && timeline.valid()) {
		// Translate the original segment control points to offsets on their owning keys.
		const auto oldKeys = timeline.keys;
		for (std::size_t i = 0; i + 1 < oldKeys.size(); ++i) {
			auto &left = timeline.keys[i], &right = timeline.keys[i + 1];
			const double span = right.time - left.time;
			const double delta = right.value - left.value;
			left.outgoing = {span / 3, delta / 3};
			if (oldKeys[i + 1].interpolation != FloatTimeline::Interpolation::Hold)
				right.incoming = {span / 3, -delta / 3};
			if (oldKeys[i].interpolation != FloatTimeline::Interpolation::Bezier) continue;
			const auto &handles = keys.at(i).at("handles");
			const double firstTime = handles.at(0).at(0).get<double>(), secondTime = handles.at(1).at(0).get<double>();
			const double firstValue = handles.at(0).at(1).get<double>(), secondValue = handles.at(1).at(1).get<double>();
			if (!std::isfinite(firstTime) || !std::isfinite(secondTime) || firstTime < 0 ||
				secondTime > 1 || firstTime > secondTime || !std::isfinite(firstValue) ||
				!std::isfinite(secondValue) || std::abs(firstValue) > FloatTimeline::maximumValue ||
				std::abs(secondValue) > FloatTimeline::maximumValue)
				throw std::runtime_error("Invalid Bézier handle");
			left.outgoing = {span * firstTime, firstValue - left.value};
			right.incoming = {span * (1 - secondTime), secondValue - right.value};
			if (right.interpolation == FloatTimeline::Interpolation::Linear)
				right.interpolation = FloatTimeline::Interpolation::Bezier;
		}
		if (timeline.keys.size() > 1) {
			auto &first = timeline.keys.front(), &last = timeline.keys.back();
			first.incoming = {first.outgoing.time, -first.outgoing.value};
			last.outgoing = {last.incoming.time, -last.incoming.value};
		}
		for (auto &key : timeline.keys) key.linked = FloatTimeline::aligned(key);
	}
	if (!timeline.valid()) throw std::runtime_error("Invalid duration, keyframe order, value, or Bézier handle");
	return timeline;
}

ofJson readTimelineJson(const std::string &path) {
	std::ifstream stream(path);
	if (!stream) throw std::runtime_error("Cannot open file");
	auto json = ofJson::parse(stream);
	const auto &version = json.at("version");
	if (!version.is_number_integer() || (version != 1 && version != timelineFormatVersion))
		throw std::runtime_error("Unsupported timeline file version");
	return json;
}

void writeJsonAtomically(const std::string &path, const ofJson &json) {
	const auto temporary = path + "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".tmp";
	try {
		std::ofstream stream(temporary);
		stream.exceptions(std::ios::failbit | std::ios::badbit);
		stream << json.dump(2) << '\n';
		stream.close();
		of::filesystem::rename(temporary, path);
	} catch (...) {
		std::error_code error;
		of::filesystem::remove(temporary, error);
		throw;
	}
}

constexpr char slotFile[] = "temporary-slots.json";

ofJson encodeSlotValue(const std::string &name, const RemoteUIParam &p) {
	ofJson entry = {{"name", name}};
	switch (p.type) {
		case REMOTEUI_PARAM_FLOAT:
			if (!std::isfinite(p.floatVal)) throw std::runtime_error("Non-finite value for " + name);
			entry["float"] = p.floatVal;
			break;
		case REMOTEUI_PARAM_INT: entry["int"] = p.intVal; break;
		case REMOTEUI_PARAM_BOOL: entry["bool"] = p.boolVal; break;
		case REMOTEUI_PARAM_STRING: entry["string"] = p.stringVal; break;
		case REMOTEUI_PARAM_ENUM:
			entry["enum"] = p.intVal;
			entry["labels"] = p.enumList;
			break;
		case REMOTEUI_PARAM_COLOR: entry["rgba"] = {p.redVal, p.greenVal, p.blueVal, p.alphaVal}; break;
		default: throw std::runtime_error("Unsupported slot parameter " + name);
	}
	return entry;
}

RemoteUIParam decodeSlotValue(const ofJson &entry) {
	RemoteUIParam p;
	if (entry.contains("float")) {
		p.type = REMOTEUI_PARAM_FLOAT;
		p.floatVal = entry.at("float").get<float>();
		if (!std::isfinite(p.floatVal)) throw std::runtime_error("Invalid slot float");
	} else if (entry.contains("int") || entry.contains("enum")) {
		const bool isEnum = entry.contains("enum");
		const auto &value = entry.at(isEnum ? "enum" : "int");
		if (!value.is_number_integer() || value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
			throw std::runtime_error("Invalid slot integer");
		p.type = isEnum ? REMOTEUI_PARAM_ENUM : REMOTEUI_PARAM_INT;
		p.intVal = value.get<int>();
		if (isEnum) p.enumList = entry.at("labels").get<std::vector<std::string>>();
	} else if (entry.contains("bool")) {
		p.type = REMOTEUI_PARAM_BOOL;
		p.boolVal = entry.at("bool").get<bool>();
	} else if (entry.contains("string")) {
		p.type = REMOTEUI_PARAM_STRING;
		p.stringVal = entry.at("string").get<std::string>();
	} else if (entry.contains("rgba")) {
		const auto &rgba = entry.at("rgba");
		if (!rgba.is_array() || rgba.size() != 4) throw std::runtime_error("Invalid slot color");
		for (const auto &channel : rgba)
			if (!channel.is_number_integer() || channel < 0 || channel > 255) throw std::runtime_error("Invalid slot color channel");
		p.type = REMOTEUI_PARAM_COLOR;
		p.redVal = rgba[0].get<unsigned char>();
		p.greenVal = rgba[1].get<unsigned char>();
		p.blueVal = rgba[2].get<unsigned char>();
		p.alphaVal = rgba[3].get<unsigned char>();
	} else throw std::runtime_error("Unknown slot parameter type");
	return p;
}
}

void ofApp::loadSlots() {
	const auto path = ClientPaths::existingSettingsFile(slotFile);
	if (!ofFile::doesFileExist(path, false)) return;
	try {
		std::ifstream stream(path);
		const auto json = ofJson::parse(stream);
		if (json.at("version") != 1 || !json.at("servers").is_object()) throw std::runtime_error("Unsupported slot file");
		decltype(slotsByServer) loaded;
		for (const auto &[server, cells] : json.at("servers").items()) {
			if (!cells.is_array() || cells.size() != slotCount) throw std::runtime_error("Invalid slot list for " + server);
			auto &slots = loaded[server];
			for (int i = 0; i < slotCount; ++i) {
				const auto &cell = cells[i];
				if (cell.is_null()) continue;
				const auto &values = cell.at("params");
				if (!values.is_array() || values.empty()) throw std::runtime_error("Invalid snapshot for " + server);
				auto &slot = slots[i];
				slot.clipboardText = cell.at("clipboardText").get<std::string>();
				for (const auto &entry : values) {
					const auto name = entry.at("name").get<std::string>();
					if (!slot.byName.emplace(name, slot.params.size()).second) throw std::runtime_error("Duplicate parameter " + name);
					slot.params.emplace_back(name, decodeSlotValue(entry));
				}
			}
		}
		slotsByServer = std::move(loaded);
		ofLogNotice("ofxRemoteUIClient") << "Loaded slots for " << slotsByServer.size() << " servers from " << path;
	} catch (const std::exception &error) {
		slotStoreReadable = false;
		ofLogError("ofxRemoteUIClient") << "Could not read " << path << ". Leaving it untouched. " << error.what();
		appendLog("Could not load " + path + ". Slot saving disabled to protect the file.");
	}
}

void ofApp::saveSlots() {
	if (!slotsDirty || !slotStoreReadable) return;
	const auto path = ClientPaths::settingsFile(slotFile);
	try {
		ofJson servers = ofJson::object();
		for (const auto &[server, slots] : slotsByServer) {
			if (std::none_of(slots.begin(), slots.end(), [](const Snapshot &slot) { return !slot.params.empty(); })) continue;
			ofJson cells(slotCount, nullptr);
			for (int i = 0; i < slotCount; ++i) {
				const auto &slot = slots[i];
				if (slot.params.empty()) continue;
				ofJson values = ofJson::array();
				for (const auto &[name, value] : slot.params) values.push_back(encodeSlotValue(name, value));
				cells[i] = {{"params", std::move(values)}, {"clipboardText", slot.clipboardText}};
			}
			servers[server] = std::move(cells);
		}
		writeJsonAtomically(path, {{"version", 1}, {"servers", std::move(servers)}});
		slotsDirty = false;
		ofLogNotice("ofxRemoteUIClient") << "Saved temporary slots to " << path;
	} catch (const std::exception &error) {
		ofLogError("ofxRemoteUIClient") << "Could not save " << path << ": " << error.what();
	}
}

void ofApp::openFloatTimeline(const std::string &name) {
	timelineParameter = name;
	timelineOperationError.clear();
	const auto *curve = findFloatTimeline(name);
	timelinePreviewTime = curve ? timelinePosition(name, *curve) : 0;
	timelineSelectedKeys.clear();
	timelineDrag = TimelineDrag::None;
	timelineOpen = true;
	timelineFocus = true;
	invalidateView();
}

const FloatTimeline *ofApp::findFloatTimeline(const std::string &name) const {
	const auto server = floatTimelines.find(bindingServer());
	if (server == floatTimelines.end()) return nullptr;
	const auto timeline = server->second.find(name);
	return timeline == server->second.end() ? nullptr : &timeline->second;
}

namespace {
double playbackPosition(const FloatTimeline &curve, double elapsed) {
	elapsed = std::max(0.0, elapsed);
	return curve.loop ? std::fmod(elapsed, curve.duration) : std::min(elapsed, curve.duration);
}
}

ofApp::TimelineMenuState ofApp::timelineMenuState() {
	TimelineMenuState state;
	if (!receivedFullSync || !client.isReadyToSend()) return state;
	const auto server = floatTimelines.find(bindingServer());
	if (server == floatTimelines.end()) return state;

	for (const auto &[name, curve] : server->second) {
		if (!client.paramExistsForName(name) || client.getParamForName(name).type != REMOTEUI_PARAM_FLOAT) continue;
		const bool playing = isTimelinePlaying(name);
		state.canPlay |= !playing;
		state.canPause |= playing;
		state.canRestart = true;
		if (state.canPlay && state.canPause) break;
	}
	return state;
}

void ofApp::controlAllTimelines(TimelineTransport command) {
	if (!receivedFullSync || !client.isReadyToSend()) return;
	const auto server = floatTimelines.find(bindingServer());
	if (server == floatTimelines.end()) return;

	const auto now = TimelineClock::now();
	for (const auto &[name, curve] : server->second) {
		switch (command) {
			case TimelineTransport::Play:
				if (!isTimelinePlaying(name)) startTimeline(name, timelinePosition(name, curve, now), now);
				break;
			case TimelineTransport::Pause:
				pauseTimeline(name, curve, now);
				break;
			case TimelineTransport::Restart:
				startTimeline(name, 0, now);
				break;
		}
	}
}

void ofApp::startTimeline(const std::string &name, double position, TimelineClock::time_point now) {
	if (!receivedFullSync || !client.isReadyToSend() || !client.paramExistsForName(name) ||
		client.getParamForName(name).type != REMOTEUI_PARAM_FLOAT) return;
	const auto *curve = findFloatTimeline(name);
	if (!curve || !curve->valid()) return;

	if (position < 0 || position >= curve->duration) position = 0;
	const auto offset = std::chrono::duration_cast<TimelineClock::duration>(std::chrono::duration<double>(position));
	playingTimelines[name] = {now - offset, now};
	timelinePositions.erase(name);
	if (timelineParameter == name) {
		timelinePreviewTime = position;
		timelineDrag = TimelineDrag::None;
	}
	invalidateView();
}

double ofApp::timelinePosition(const std::string &name, const FloatTimeline &curve, TimelineClock::time_point now) const {
	const auto playing = playingTimelines.find(name);
	if (playing != playingTimelines.end())
		return playbackPosition(curve, std::chrono::duration<double>(now - playing->second.start).count());
	const auto position = timelinePositions.find(name);
	return position == timelinePositions.end() ? 0.0 : std::min(position->second, curve.duration);
}

void ofApp::pauseTimeline(const std::string &name, const FloatTimeline &curve, TimelineClock::time_point now) {
	const auto playing = playingTimelines.find(name);
	if (playing == playingTimelines.end()) return;
	const double position = playbackPosition(curve, std::chrono::duration<double>(now - playing->second.start).count());
	playingTimelines.erase(playing);
	timelinePositions[name] = position;
	if (timelineParameter == name) timelinePreviewTime = position;
	invalidateView();
}

bool ofApp::isTimelinePlaying(const std::string &name) const {
	return playingTimelines.count(name) != 0;
}

void ofApp::stopTimeline(const std::string &name) {
	const bool wasPlaying = playingTimelines.erase(name) != 0;
	const bool hadPosition = timelinePositions.erase(name) != 0;
	if (wasPlaying || hadPosition) {
		if (timelineParameter == name) timelinePreviewTime = 0;
		viewDirty = true;
	}
}

void ofApp::updateFloatTimelines(TimelineClock::time_point now) {
	if (playingTimelines.empty() || !receivedFullSync || !client.isReadyToSend()) return;
	const auto server = floatTimelines.find(bindingServer());
	if (server == floatTimelines.end()) {
		playingTimelines.clear();
		timelinePositions.clear();
		return;
	}
	for (auto playback = playingTimelines.begin(); playback != playingTimelines.end();) {
		const auto &name = playback->first;
		const auto track = server->second.find(name);
		if (track == server->second.end() || !client.paramExistsForName(name)) {
			playback = playingTimelines.erase(playback);
			viewDirty = true;
			continue;
		}
		auto parameter = client.getParamForName(name);
		if (parameter.type != REMOTEUI_PARAM_FLOAT) {
			playback = playingTimelines.erase(playback);
			viewDirty = true;
			continue;
		}
		const auto &curve = track->second;
		const double elapsed = std::max(0.0, std::chrono::duration<double>(now - playback->second.start).count());
		const bool finished = !curve.loop && elapsed >= curve.duration;
		if (finished || now >= playback->second.nextSend) {
			const double time = playbackPosition(curve, elapsed);
			double value = curve.sample(time);
			if (std::isfinite(parameter.minFloat) && std::isfinite(parameter.maxFloat) && parameter.minFloat < parameter.maxFloat)
				value = std::clamp(value, double(parameter.minFloat), double(parameter.maxFloat));
			const float next = static_cast<float>(value);
			if (finished || next != parameter.floatVal) {
				parameter.floatVal = next;
				sendParameterValue(name, parameter);
				viewDirty = true;
			}
			if (finished) {
				timelinePositions[name] = curve.duration;
				if (timelineParameter == name) timelinePreviewTime = curve.duration;
				playback = playingTimelines.erase(playback);
				continue;
			}
			constexpr auto interval = std::chrono::nanoseconds(16666667);
			const auto deadline = playback->second.nextSend;
			playback->second.nextSend = (now - deadline >= interval * 2 ? now : deadline) + interval;
		}
		++playback;
	}
}

void ofApp::timelineEdited() {
	timelinesDirty = true;
	timelineSaveAfter = TimelineClock::now() + std::chrono::milliseconds(350);
	invalidateView();
}

void ofApp::loadFloatTimelines() {
	const auto path = ClientPaths::existingSettingsFile(timelineFile);
	if (!ofFile::doesFileExist(path, false)) return;
	try {
		const auto json = readTimelineJson(path);
		const auto &servers = json.at("servers");
		if (!servers.is_object()) throw std::runtime_error("Invalid server list");
		decltype(floatTimelines) loaded;
		for (const auto &server : servers.items()) {
			if (!server.value().is_object()) throw std::runtime_error("Invalid parameter list");
			for (const auto &entry : server.value().items())
				loaded[server.key()].emplace(entry.key(), decodeTimeline(entry.value(), json.at("version").get<int>()));
		}
		floatTimelines = std::move(loaded);
	} catch (const std::exception &error) {
		timelineStoreReadable = false;
		timelineFileError = "Could not load saved timelines. Export new curves to save them. " + std::string(error.what());
		appendLog(timelineFileError);
	}
}

void ofApp::saveFloatTimelines() {
	if (!timelinesDirty || !timelineStoreReadable || timelineDrag != TimelineDrag::None) return;
	try {
		ofJson servers = ofJson::object();
		for (const auto &[server, timelines] : floatTimelines)
			for (const auto &[name, timeline] : timelines)
				servers[server][name] = encodeTimeline(timeline);
		writeJsonAtomically(ClientPaths::settingsFile(timelineFile), {{"version", timelineFormatVersion}, {"servers", std::move(servers)}});
		timelinesDirty = false;
		timelineFileError.clear();
	} catch (const std::exception &error) {
		if (timelineFileError.empty()) appendLog("Could not save float timelines: " + std::string(error.what()));
		timelineFileError = "Could not save float timelines. " + std::string(error.what());
		timelineSaveAfter = TimelineClock::now() + std::chrono::seconds(10);
	}
}

void ofApp::importFloatTimeline(FloatTimeline &timeline) {
	auto file = ofSystemLoadDialog("Import Float Timeline");
	if (!file.bSuccess) return;
	try {
		const auto json = readTimelineJson(file.getPath());
		auto imported = decodeTimeline(json.at("timeline"), json.at("version").get<int>());
		stopTimeline(timelineParameter);
		timeline = std::move(imported);
		timelinePreviewTime = 0;
		timelineSelectedKeys.clear();
		timelineEdited();
		appendLog("Imported float timeline for " + timelineParameter);
	} catch (const std::exception &error) {
		timelineOperationError = "Could not import timeline. " + std::string(error.what());
		appendLog(timelineOperationError);
	}
}

void ofApp::exportFloatTimeline(const FloatTimeline &timeline) {
	auto file = ofSystemSaveDialog("float-timeline.json", "Export Float Timeline");
	if (!file.bSuccess) return;
	try {
		writeJsonAtomically(file.getPath(), {{"version", timelineFormatVersion}, {"timeline", encodeTimeline(timeline)}});
		appendLog("Exported float timeline for " + timelineParameter);
	} catch (const std::exception &error) {
		timelineOperationError = "Could not export timeline. " + std::string(error.what());
		appendLog(timelineOperationError);
	}
}

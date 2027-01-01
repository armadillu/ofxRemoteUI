#include "ofApp.h"
#include "imgui.h"
#include "ofAppImGuiHelpers.h"
#include "ClientStyle.h"
#include "AboutIconData.h"

#if __has_include("BuildCommit.h")
#include "BuildCommit.h"
#else
#define OFX_REMOTEUI_BUILD_COMMIT "unknown"
#endif

#include <algorithm>
#include <cstdio>

using namespace ofAppImGuiHelpers;

void ofApp::drawAboutPanel() {
	if (!aboutIconLoaded) {
		aboutIconLoaded = true;
		const bool useArbTex = ofGetUsingArbTex();
		ofDisableArbTex();
		ofLoadImage(aboutIcon, ofBuffer(reinterpret_cast<const char *>(remoteUIAboutIcon), remoteUIAboutIcon_len));
		if (useArbTex) ofEnableArbTex();
	}
	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Appearing, ImVec2(.5f, .5f));
	ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_Always);
	prepareSecondaryWindow();
	if (!ImGui::Begin("About ofxRemoteUI", &showAbout, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoResize)) { ImGui::End(); return; }
	const auto centerItem = [](float width) {
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (ImGui::GetContentRegionAvail().x - width) * .5f));
	};
	const auto centeredText = [&](const char *text) {
		centerItem(ImGui::CalcTextSize(text).x);
		ImGui::TextUnformatted(text);
	};
	ImGui::Spacing();
	if (aboutIcon.isAllocated()) {
		centerItem(96.f);
		ImGui::Image(static_cast<ImTextureID>(aboutIcon.getTextureData().textureID), ImVec2(96, 96));
	}
	ImGui::Spacing();
	ImGui::PushFont(gui.getGroupHeaderFont(), ImGui::GetStyle().FontSizeBase * 1.3f);
	centeredText("ofxRemoteUI");
	ImGui::PopFont();
	ImGui::Spacing();
	centeredText("By Oriol Ferrer Mesià");
	centeredText("Build: " __DATE__ " " __TIME__);
	centeredText("Git commit:");
	const std::string commit = OFX_REMOTEUI_BUILD_COMMIT;
	centeredText(commit.substr(0, 20).c_str());
	if (commit.size() > 20) centeredText(commit.substr(20).c_str());
	ImGui::Spacing();
	centerItem(ImGui::CalcTextSize("GitHub project").x);
	if (ImGui::TextLink("GitHub project")) ofLaunchBrowser("https://github.com/armadillu/ofxRemoteUI");
	ImGui::End();
}

void ofApp::drawLogPanel() {
	ImGui::SetNextWindowSize(ImVec2(650, 190), ImGuiCond_FirstUseEver);
	prepareSecondaryWindow();
	if (!ImGui::Begin("Action log", &showLogPanel, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
	if (ImGui::SmallButton("Clear")) logLines.clear();
	ImGui::SameLine(); ImGui::TextDisabled("%zu events", logLines.size());
	ImGui::BeginChild("log-scroll", ImVec2(0, 0), true);
	for (const auto &line : logLines) ImGui::TextUnformatted(line.c_str());
	if (autoScrollLog && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.f);
	ImGui::EndChild();
	ImGui::End();
}

void ofApp::drawServerLogPanel() {
	ImGui::SetNextWindowSize(ImVec2(650, 190), ImGuiCond_FirstUseEver);
	prepareSecondaryWindow();
	if (!ImGui::Begin("Server log", &showServerLogPanel, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
	if (ImGui::SmallButton("Clear")) serverLogLines.clear();
	ImGui::SameLine(); ImGui::TextDisabled("%zu lines", serverLogLines.size());
	ImGui::BeginChild("server-log-scroll", ImVec2(0, 0), true);
	for (const auto &line : serverLogLines) ImGui::TextUnformatted(line.c_str());
	if (autoScrollLog && ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1.f);
	ImGui::EndChild();
	ImGui::End();
}

void ofApp::drawSettingsPanel() {
	ImGui::SetNextWindowSize(ImVec2(350, 425), ImGuiCond_Always);
	prepareSecondaryWindow();
	if (!ImGui::Begin("Settings", &showSettings, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoResize)) { ImGui::End(); return; }
	framedCheckbox("Auto-connect to new servers", &autoConnectToNewServers);
	ImGui::Indent();
	framedCheckbox("Only auto-connect to localhost servers", &onlyAutoConnectToLocalHost);
	ImGui::Unindent();
	if (framedCheckbox("Always on top", &alwaysOnTop)) setAlwaysOnTop(alwaysOnTop);
	framedCheckbox("External buttons toggle", &controllers.toggleButtons);
	framedCheckbox("Color knobs control alpha", &controllers.colorControlsAlpha);
	framedCheckbox("Show color parameters as HSVA", &colorParamsUseHsv);
	framedCheckbox("Highlight changes after loading presets", &highlightPresetDiff);
	framedCheckbox("Auto-scroll logs", &autoScrollLog);
	ImGui::SliderFloat("Scroll wheel gain", &scrollWheelGain, 0.1f, 10.f, "%.1fx");
	float uiScalePercent = parameterFontScale(rowHeight) * 100.f;
	if (ImGui::SliderFloat("UI Scale", &uiScalePercent, 100.f * 12.f / ClientStyle::baseFontSize, 100.f * 29.f / ClientStyle::baseFontSize, "%.0f%%")) rowHeight = 2.f + ClientStyle::baseFontSize * uiScalePercent / 100.f;
	ImGui::SliderFloat("Column width", &columnBaseWidth, 220.f, 500.f, "%.0f px");
	if (ImGui::IsItemHovered()) ImGui::SetTooltip("Smaller values allow more columns. The threshold also follows parameter row height.");
	if (ImGui::ColorEdit3("Window color", windowColor)) applyWindowColor(windowColor);
	float opacityPercent = windowOpacity * 100.f;
	if (ImGui::SliderFloat("Window opacity", &opacityPercent, 20.f, 100.f, "%.0f%%")) { windowOpacity = opacityPercent / 100.f; applyWindowOpacity(); }
	ImGui::Spacing();
	ImGui::Spacing();
	const float saveButtonWidth = ImGui::CalcTextSize("Save preferences").x + ImGui::GetStyle().FramePadding.x * 2.f;
	ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - saveButtonWidth);
	if (ImGui::Button("Save preferences", ImVec2(saveButtonWidth, 0))) savePreferences();
	ImGui::End();
}

void ofApp::drawRemixPanel() {
	const auto &style = ImGui::GetStyle();
	const float font = ImGui::GetFontSize();
	const float gap = std::round(font * .6f);
	const float comboWidth = std::ceil(std::max(ImGui::CalcTextSize("Select…").x, ImGui::CalcTextSize("Slot 7").x)
		+ 2.f * style.FramePadding.x + ImGui::GetFrameHeight());
	const float sides = 2.f * (style.WindowPadding.x + comboWidth + gap);
	const float height = 2.f * (ImGui::GetFrameHeight() + style.WindowPadding.y) +
		ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeightWithSpacing();
	ImGui::SetNextWindowSize(ImVec2(sides + 20.f * font, height), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(sides + 9.f * font, height), ImVec2(FLT_MAX, height));
	prepareSecondaryWindow();
	if (!ImGui::Begin("Remix Mode", &showRemix, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
		finishRemix();
		ImGui::End();
		return;
	}

	const auto &slots = slotsByServer[slotServer()];
	const bool enoughSlots = std::count_if(slots.begin(), slots.end(),
		[](const Snapshot &slot) { return !slot.params.empty(); }) >= 2;
	const bool ready = canApplySlotValues();
	auto drawSelector = [&](const char *id, int &selected, int &other) {
		const std::string preview = selected < 0 ? "Select…" : "Slot " + ofToString(selected + 1);
		ImGui::BeginDisabled(!enoughSlots || !ready || remixDrag.has_value());
		ImGui::SetNextItemWidth(comboWidth);
		if (ImGui::BeginCombo(id, preview.c_str())) {
			for (int i = 0; i < slotCount; ++i) {
				if (slots[i].params.empty()) continue;
				const bool swap = i == other;
				const std::string label = "Slot " + ofToString(i + 1);
				if (ImGui::Selectable(label.c_str(), selected == i, swap && selected < 0 ? ImGuiSelectableFlags_Disabled : 0)) {
					pendingRemixPosition.reset();
					if (swap) std::swap(selected, other);
					else selected = i;
				}
				if (swap && selected >= 0 && ImGui::IsItemHovered()) ImGui::SetTooltip("Swap the two slots");
			}
			ImGui::EndCombo();
		}
		ImGui::EndDisabled();
	};

	const ImVec2 top = ImGui::GetCursorScreenPos();
	const float width = ImGui::GetContentRegionAvail().x;
	ImGui::Dummy(ImVec2(0, ImGui::GetTextLineHeight()));
	drawSelector("##left-slot", remixLeft, remixRight);
	ImGui::SameLine(0.f, gap);
	const bool selected = hasRemixPair();
	const bool enabled = enoughSlots && selected && ready;
	ImGui::BeginDisabled(!enabled);
	ImGui::SetNextItemWidth(width - 2.f * (comboWidth + gap));
	const bool moved = ImGui::SliderFloat("##remix", &remixPosition, 0.f, 1.f, "",
		ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat);
	const auto start = ImGui::GetItemRectMin();
	const auto end = ImGui::GetItemRectMax();
	const float center = std::floor((start.x + end.x) * .5f) + .5f;
	auto *draw = ImGui::GetWindowDrawList();
	draw->AddLine(ImVec2(center, start.y + 4.f), ImVec2(center, end.y - 4.f), ImGui::GetColorU32(ImGuiCol_TextDisabled));
	if (enabled && (moved || ImGui::IsItemActivated() || remixDrag)) updateRemix(!ImGui::IsItemActive());
	else if (remixDrag) finishRemix();
	ImGui::EndDisabled();
	ImGui::SameLine(0.f, gap);
	drawSelector("##right-slot", remixRight, remixLeft);

	std::string caption;
	if (!client.isReadyToSend() || !receivedFullSync) caption = "Connect and sync to remix";
	else if (continuousRefresh) caption = "Turn off Non-Stop to remix";
	else if (!enoughSlots) caption = "Capture at least two temporary slots";
	else if (!selected) caption = "Select two different slots";
	else if (!ready) caption = "Waiting for sync or edit to finish";
	else {
		caption = ofToString(remixPosition, 3);
		const auto muted = ImGui::GetColorU32(ImGuiCol_TextDisabled);
		draw->AddText(ImVec2(start.x, top.y), muted, "0");
		draw->AddText(ImVec2(end.x - ImGui::CalcTextSize("1").x, top.y), muted, "1");
	}
	draw->AddText(ImVec2(top.x + (width - ImGui::CalcTextSize(caption.c_str()).x) * .5f, top.y),
		ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled), caption.c_str());

	const char *bindLabel = "Bind Controller";
	const float bindWidth = ImGui::CalcTextSize(bindLabel).x + 2.f * style.FramePadding.x;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (width - bindWidth) * .5f);
	ImGui::BeginDisabled(!enabled || remixDrag.has_value());
	if (ImGui::Button(bindLabel)) {
		controllers.beginLearn(ControllerBindings::remixTarget());
		bindingPopupRequested = true;
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
		ImGui::SetTooltip("Bind a MIDI control or joystick axis. Active only while Remix Mode is open.");
	ImGui::End();
}

void ofApp::drawBindingsPanel() {
	ImGui::SetNextWindowSize(ImVec2(720, 300), ImGuiCond_FirstUseEver);
	if (focusBindings) { ImGui::SetNextWindowFocus(); focusBindings = false; }
	prepareSecondaryWindow();
	if (!ImGui::Begin("Controller bindings", &showBindings, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
#ifdef OFX_REMOTEUI_USE_SDL
	int joystickBackend = controllers.usingSdlJoystick() ? 0 : 1;
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.f);
	if (ImGui::Combo("Joystick backend", &joystickBackend, "SDL\0GLFW\0")) {
		controllers.selectJoystickBackend(joystickBackend == 0);
		controllers.preferSdlJoystick = controllers.usingSdlJoystick();
		savePreferences();
	}
#endif
	const auto joysticks = controllers.connectedJoysticks();
	if (joysticks.empty()) ImGui::TextDisabled("No joystick detected");
	else ImGui::TextWrapped("%s", ofJoinString(joysticks, ", ").c_str());
	std::vector<std::string> servers;
	for (const auto &binding : controllers.bindings) servers.push_back(binding.server);
	if (client.isReadyToSend()) servers.push_back(bindingServer());
	if (!bindingServerFilter.empty()) servers.push_back(bindingServerFilter);
	std::sort(servers.begin(), servers.end());
	servers.erase(std::unique(servers.begin(), servers.end()), servers.end());
	const char *serverFilterLabel = bindingServerFilter.empty() ? "All servers" : bindingServerFilter.c_str();
	if (ImGui::BeginTable("binding-filters", 2, ImGuiTableFlags_SizingStretchSame)) {
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Filter By Server:");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(-1.f);
		if (ImGui::BeginCombo("##server-filter", serverFilterLabel)) {
			if (ImGui::Selectable("All servers", bindingServerFilter.empty())) bindingServerFilter.clear();
			for (const auto &server : servers) {
				if (server.empty()) continue;
				if (ImGui::Selectable(server.c_str(), bindingServerFilter == server)) bindingServerFilter = server;
			}
			ImGui::EndCombo();
		}
		ImGui::TableNextColumn();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Filter By Param:");
		ImGui::SameLine();
		const float clearButtonWidth = ImGui::CalcTextSize("Clear").x + ImGui::GetStyle().FramePadding.x * 2.f;
		const float searchWidth = std::max(1.f, ImGui::GetContentRegionAvail().x - clearButtonWidth - ImGui::GetStyle().ItemSpacing.x);
		ImGui::SetNextItemWidth(searchWidth);
		ImGui::InputTextWithHint("##binding-param-filter", "Search parameter names", bindingSearchBuffer, sizeof(bindingSearchBuffer));
		ImGui::SameLine();
		if (ImGui::Button("Clear", ImVec2(clearButtonWidth, 0))) bindingSearchBuffer[0] = '\0';
		ImGui::EndTable();
	}
	ImGui::Separator();
	std::vector<size_t> visibleBindingIndices;
	visibleBindingIndices.reserve(controllers.bindings.size());
	for (size_t i = 0; i < controllers.bindings.size(); ++i) {
		if (ControllerBindings::matchesFilters(controllers.bindings[i], bindingServerFilter, bindingSearchBuffer)) visibleBindingIndices.push_back(i);
	}
	const bool any = !visibleBindingIndices.empty();
	const float buttonRowHeight = ImGui::GetFrameHeight();
	const float footerSpace = buttonRowHeight + ImGui::GetStyle().ItemSpacing.y * 2.f + 1.f;
	ImGui::BeginChild("bindings-list", ImVec2(0, -footerSpace));
	const float removeColumnWidth = std::max(ImGui::CalcTextSize("Remove").x, ImGui::CalcTextSize("Action").x) + ImGui::GetStyle().FramePadding.x * 2.f + ImGui::GetStyle().CellPadding.x * 2.f;
	const float invertColumnWidth = ImGui::CalcTextSize("Invert").x + ImGui::GetStyle().FramePadding.x * 2.f + ImGui::GetStyle().CellPadding.x * 2.f;
	const float tableInnerWidth = std::max(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize() * 36.f + removeColumnWidth);
	if (ImGui::BeginTable("bindings-table", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollX, ImVec2(0, 0), tableInnerWidth)) {
	ImGui::TableSetupColumn("Parameter", ImGuiTableColumnFlags_WidthStretch, 1.2f);
	ImGui::TableSetupColumn("Controller", ImGuiTableColumnFlags_WidthStretch, 2.0f);
	ImGui::TableSetupColumn("Server", ImGuiTableColumnFlags_WidthStretch, 1.0f);
	ImGui::TableSetupColumn("Invert", ImGuiTableColumnFlags_WidthFixed, invertColumnWidth);
	ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, removeColumnWidth);
	ImGui::TableHeadersRow();
		size_t pendingRemoval = controllers.bindings.size();
		ImGuiListClipper clipper;
		clipper.Begin((int)visibleBindingIndices.size());
		while (clipper.Step()) for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
		const size_t i = visibleBindingIndices[(size_t)row];
		const auto &b = controllers.bindings[i];
		ImGui::PushID((int)i);
		ImGui::TableNextRow();
		if (controllers.wasRecentlyActivated(b)) {
			const ImVec4 activeRowColor(
				windowColor[0] + (1.f - windowColor[0]) * .28f,
				windowColor[1] + (1.f - windowColor[1]) * .28f,
				windowColor[2] + (1.f - windowColor[2]) * .28f,
				1.f);
			ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::ColorConvertFloat4ToU32(activeRowColor));
		}
		ImGui::TableNextColumn();
		if (!b.target.remixFader && client.isReadyToSend() && b.server == bindingServer() && client.paramExistsForName(b.target.name)) {
			const auto param = client.getParamForName(b.target.name);
			if (param.a) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, IM_COL32(25 + param.r * 35 / 100, 25 + param.g * 35 / 100, 25 + param.b * 35 / 100, 255));
		}
		ImGui::TextUnformatted(b.target.name.c_str());
		if (b.target.remixFader && ImGui::IsItemHovered()) ImGui::SetTooltip("Controls the fader in the Remix Mode window.");
		ImGui::TableNextColumn();
		const std::string controllerLabel = ControllerBindings::label(b);
		ImGui::TextUnformatted(controllerLabel.c_str());
		ImGui::TableNextColumn(); ImGui::TextUnformatted(b.server.c_str());
		ImGui::TableNextColumn();
		const bool analogRange = b.kind == "MIDI CC" || b.kind == "Joystick Axis";
		bool invertRange = b.invertRange;
		ImGui::BeginDisabled(!analogRange);
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (ImGui::GetContentRegionAvail().x - ImGui::GetFrameHeight()) * .5f));
		if (ImGui::Checkbox("##invert-range", &invertRange) && analogRange) controllers.setRangeInverted(i, invertRange);
		ImGui::EndDisabled();
		ImGui::TableNextColumn(); bool remove = ImGui::SmallButton("Remove");
		ImGui::PopID();
		if (remove) pendingRemoval = i;
	}
	if (!any) {
		ImGui::TableNextRow();
		ImGui::TableNextColumn();
		ImGui::TextWrapped("%s", (!bindingServerFilter.empty() || bindingSearchBuffer[0] != '\0') ? "No bindings match these filters." : "No controls are bound yet.");
	}
		ImGui::EndTable();
		if (pendingRemoval < controllers.bindings.size()) controllers.remove(pendingRemoval);
	}
	ImGui::EndChild();
	ImGui::Separator();
	const float removeAllWidth = ImGui::CalcTextSize("Remove All Bindings").x + ImGui::GetStyle().FramePadding.x * 2.f;
	const float importWidth = ImGui::CalcTextSize("Import Bindings...").x + ImGui::GetStyle().FramePadding.x * 2.f;
	const float exportWidth = ImGui::CalcTextSize("Export Bindings...").x + ImGui::GetStyle().FramePadding.x * 2.f;
	const float buttonsWidth = removeAllWidth + ImGui::GetStyle().ItemSpacing.x * 2.f + importWidth + exportWidth;
	ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - buttonsWidth);
	ImGui::BeginDisabled(controllers.bindings.empty());
	if (ImGui::Button("Remove All Bindings", ImVec2(removeAllWidth, 0))) ImGui::OpenPopup("Confirm remove all bindings");
	ImGui::EndDisabled();
	if (ImGui::BeginPopupModal("Confirm remove all bindings", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextUnformatted("Remove all controller bindings from every server?");
		ImGui::Spacing();
		if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
		ImGui::SameLine();
		if (ImGui::Button("Remove All")) {
			controllers.removeAll();
			appendLog("Removed all controller bindings");
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("Import Bindings...", ImVec2(importWidth, 0))) chooseControllerBindingsFile();
	ImGui::SameLine();
	if (ImGui::Button("Export Bindings...", ImVec2(exportWidth, 0))) exportControllerBindingsFile();
	ImGui::End();

}


void ofApp::drawFloatTimeline() {
	if (!client.isReadyToSend() || !client.paramExistsForName(timelineParameter)) {
		timelineOpen = false;
		timelineDrag = TimelineDrag::None;
		return;
	}
	const auto parameter = client.getParamForName(timelineParameter);
	if (parameter.type != REMOTEUI_PARAM_FLOAT) {
		timelineOpen = false;
		timelineDrag = TimelineDrag::None;
		return;
	}

	ImGui::SetNextWindowSize(ImVec2(610, 460), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(480, 370), ImVec2(FLT_MAX, FLT_MAX));
	if (timelineFocus) {
		ImGui::SetNextWindowFocus();
		timelineFocus = false;
	}
	prepareSecondaryWindow();
	if (!ImGui::Begin("Float Timeline", &timelineOpen, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) timelineDrag = TimelineDrag::None;
		ImGui::End();
		return;
	}
	const float font = ImGui::GetFontSize();
	ImGui::PushFont(nullptr, font * 1.16f);
	ImGui::TextWrapped("%s", timelineParameter.c_str());
	ImGui::PopFont();
	ImGui::Spacing();

	auto &tracks = floatTimelines[bindingServer()];
	auto track = tracks.find(timelineParameter);
	if (track == tracks.end()) {
		if (ImGui::Button("Create Timeline")) {
			FloatTimeline curve;
			const double value = std::isfinite(parameter.floatVal) ? parameter.floatVal : 0.0;
			curve.keys = {{0, value}, {curve.duration, value}};
			curve.makeBezier(0);
			curve.makeBezier(1);
			tracks.emplace(timelineParameter, std::move(curve));
			timelineEdited();
		}
		ImGui::SameLine();
		if (ImGui::Button("Import…")) {
			FloatTimeline imported;
			timelineOperationError.clear();
			importFloatTimeline(imported);
			if (!imported.keys.empty()) tracks.emplace(timelineParameter, std::move(imported));
		}
		if (!timelineOperationError.empty()) ImGui::TextWrapped("%s", timelineOperationError.c_str());
		ImGui::End();
		return;
	}

	auto &curve = track->second;
	bool playing = isTimelinePlaying(timelineParameter);
	const bool editorShortcuts = ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput &&
		!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
	const bool togglePlayback = editorShortcuts && ImGui::Shortcut(ImGuiKey_Space);
	const bool deletePressed = editorShortcuts && ImGui::Shortcut(ImGuiKey_Delete);
	const bool backspacePressed = editorShortcuts && ImGui::Shortcut(ImGuiKey_Backspace);
	ImGui::BeginDisabled(!receivedFullSync);
	const bool transportClicked = ImGui::Button(playing ? "Pause###timeline-transport" : "Play###timeline-transport",
		ImVec2(font * 4, 0));
	ImGui::EndDisabled();
	if (receivedFullSync && (transportClicked || togglePlayback)) {
		if (playing) pauseTimeline(timelineParameter, curve);
		else startTimeline(timelineParameter, timelinePreviewTime);
		playing = isTimelinePlaying(timelineParameter);
	}
	if (!playing && (deletePressed || backspacePressed) && timelineDrag == TimelineDrag::None &&
		!timelineSelectedKeys.empty() && timelineSelectedKeys.size() < curve.keys.size()) {
		// Erase in reverse so all selected indices stay valid.
		for (auto key = timelineSelectedKeys.rbegin(); key != timelineSelectedKeys.rend(); ++key)
			curve.keys.erase(curve.keys.begin() + *key);
		timelineSelectedKeys.clear();
		timelineEdited();
	}
	ImGui::SameLine(0.f, font);
	ImGui::BeginDisabled(playing);
	ImGui::SetNextItemWidth(font * 5);
	int playbackMode = curve.loop ? 1 : 0;
	if (ImGui::Combo("##playback-mode", &playbackMode, "Once\0Loop\0")) {
		curve.loop = playbackMode == 1;
		timelineEdited();
	}
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("Playback mode");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(font * 4.5f);
	double duration = curve.duration;
	if (ImGui::InputDouble("Duration (s)", &duration, 0, 0, "%.6g") && std::isfinite(duration)) {
		double minimum = FloatTimeline::minimumDuration;
		for (std::size_t i = 1; i < curve.keys.size(); ++i) {
			const double gap = curve.keys[i].time - curve.keys[i - 1].time;
			minimum = std::max(minimum, FloatTimeline::timeSpacing * curve.duration / gap);
		}
		const double nextDuration = std::clamp(duration, std::min(minimum, curve.duration), FloatTimeline::maximumDuration);
		for (auto &key : curve.keys) {
			key.time = key.time / curve.duration * nextDuration;
			key.incoming.time = key.incoming.time / curve.duration * nextDuration;
			key.outgoing.time = key.outgoing.time / curve.duration * nextDuration;
			// Dormant handles can grow beyond the timeline when the duration changes.
			const double longest = std::max(key.incoming.time, key.outgoing.time);
			if (longest > FloatTimeline::maximumDuration) {
				const double scale = FloatTimeline::maximumDuration / longest;
				key.incoming = {key.incoming.time * scale, key.incoming.value * scale};
				key.outgoing = {key.outgoing.time * scale, key.outgoing.value * scale};
			}
		}
		timelinePreviewTime = timelinePreviewTime / curve.duration * nextDuration;
		if (const auto position = timelinePositions.find(timelineParameter); position != timelinePositions.end())
			position->second = position->second / curve.duration * nextDuration;
		curve.duration = nextDuration;
		timelineEdited();
	}
	ImGui::EndDisabled();

	if (playing) timelinePreviewTime = timelinePosition(timelineParameter, curve);
	const bool bounded = std::isfinite(parameter.minFloat) && std::isfinite(parameter.maxFloat) && parameter.minFloat < parameter.maxFloat;
	const double editMin = bounded ? parameter.minFloat : -FloatTimeline::maximumValue;
	const double editMax = bounded ? parameter.maxFloat : FloatTimeline::maximumValue;
	double valueMin = bounded ? editMin : curve.keys.front().value;
	double valueMax = bounded ? editMax : curve.keys.front().value;
	if (timelineDrag != TimelineDrag::None && timelineDrag != TimelineDrag::Playhead) {
		valueMin = timelineDragValueMin;
		valueMax = timelineDragValueMax;
	} else {
		for (std::size_t i = 0; i < curve.keys.size(); ++i) {
			const auto &key = curve.keys[i];
			valueMin = std::min(valueMin, key.value);
			valueMax = std::max(valueMax, key.value);
			if (i + 1 < curve.keys.size() && curve.isBezierSegment(i)) {
				const auto handles = curve.segment(i);
				const double outgoing = key.value + handles.outgoing.value;
				const double incoming = curve.keys[i + 1].value + handles.incoming.value;
				valueMin = std::min({valueMin, outgoing, incoming});
				valueMax = std::max({valueMax, outgoing, incoming});
			}
		}
		const double range = valueMax - valueMin;
		const double padding = range > 0 ? range * .06 : std::max(1.0, std::abs(valueMin) * .1);
		valueMin -= padding;
		valueMax += padding;
	}

	ImGui::Spacing();
	const ImVec2 canvas = ImGui::GetCursorScreenPos();
	const ImVec2 available = ImGui::GetContentRegionAvail();
	const auto &style = ImGui::GetStyle();
	const float rowSpacing = style.ItemSpacing.y;
	const float frameHeight = ImGui::GetFrameHeight();
	// Reserve both inspector rows even when only part of the inspector is visible.
	const float inspectorHeight = 2 * ImGui::GetFrameHeightWithSpacing();
	const float footerHeight = ImGui::GetTextLineHeight() + style.SeparatorSize + inspectorHeight + frameHeight + 3 * rowSpacing;
	const ImVec2 size(std::max(1.f, available.x), std::max(font * 9.f, available.y - footerHeight));
	const ImVec2 min(canvas.x + std::min(size.x * .34f, font * 5.5f), canvas.y + font * .6f);
	const ImVec2 max(std::max(min.x + 1.f, canvas.x + size.x - font * 1.7f), canvas.y + size.y - font * 1.5f);
	ImGui::InvisibleButton("##curve", size);
	const auto toScreen = [&](double time, double value) {
		return ImVec2(min.x + float(time / curve.duration) * (max.x - min.x),
			max.y - float((value - valueMin) / (valueMax - valueMin)) * (max.y - min.y));
	};
	const auto toTime = [&](float x) { return std::clamp(double(x - min.x) / (max.x - min.x), 0.0, 1.0) * curve.duration; };
	const auto toValue = [&](float y) {
		return std::lerp(valueMin, valueMax, std::clamp(double(max.y - y) / (max.y - min.y), 0.0, 1.0));
	};
	const auto moveKey = [&](std::size_t index, double time, double value) {
		const double earliest = index ? curve.keys[index - 1].time + FloatTimeline::timeSpacing : 0;
		const double latest = index + 1 < curve.keys.size() ? curve.keys[index + 1].time - FloatTimeline::timeSpacing : curve.duration;
		auto &key = curve.keys[index];
		if (earliest <= latest) key.time = std::clamp(time, earliest, latest);
		key.value = std::clamp(value, editMin, editMax);
	};

	const ImVec2 mouse = ImGui::GetMousePos();
	const auto distanceSquared = [&](ImVec2 point) {
		const float dx = mouse.x - point.x, dy = mouse.y - point.y;
		return dx * dx + dy * dy;
	};
	const float hitRadiusSquared = font * font * .23f;
	const auto isBezier = [&](std::size_t index) {
		return curve.keys[index].interpolation == FloatTimeline::Interpolation::Bezier;
	};
	const auto hasIncoming = [&](std::size_t index) {
		return isBezier(index) && index > 0 && curve.keys[index - 1].interpolation != FloatTimeline::Interpolation::Hold;
	};
	const auto hasOutgoing = [&](std::size_t index) {
		return isBezier(index) && index + 1 < curve.keys.size();
	};
	const auto handlePosition = [&](std::size_t index, bool incoming) {
		const auto &key = curve.keys[index];
		const auto handles = curve.segment(incoming ? index - 1 : index);
		const auto &handle = incoming ? handles.incoming : handles.outgoing;
		return toScreen(key.time + (incoming ? -handle.time : handle.time), key.value + handle.value);
	};
	const auto pickHandle = [&] {
		float closest = hitRadiusSquared;
		TimelineDrag hit = TimelineDrag::None;
		const auto consider = [&](std::size_t index, bool incoming) {
			const float distance = distanceSquared(handlePosition(index, incoming));
			if (distance > closest) return;
			closest = distance;
			timelineDragHandleKey = index;
			hit = incoming ? TimelineDrag::IncomingHandle : TimelineDrag::OutgoingHandle;
		};
		for (const auto index : timelineSelectedKeys) {
			if (hasIncoming(index)) consider(index, true);
			if (hasOutgoing(index)) consider(index, false);
		}
		return hit;
	};

	const float playheadHitWidth = font * .28f;
	const bool onPlayhead = std::abs(mouse.x - toScreen(timelinePreviewTime, 0).x) <= playheadHitWidth &&
		mouse.y >= min.y - playheadHitWidth && mouse.y <= max.y;
	const bool onPlot = mouse.x >= min.x && mouse.x <= max.x && mouse.y >= min.y && mouse.y <= max.y;
	if (!playing && ImGui::IsItemClicked()) {
		timelineDrag = TimelineDrag::None;
		timelineDragOrigin = {mouse.x, mouse.y};
		timelineDragValueMin = valueMin;
		timelineDragValueMax = valueMax;

		std::size_t hitKey = curve.keys.size();
		float closest = hitRadiusSquared;
		for (std::size_t i = 0; i < curve.keys.size(); ++i) {
			const auto &key = curve.keys[i];
			const float distance = distanceSquared(toScreen(key.time, key.value));
			if (distance <= closest) {
				hitKey = i;
				closest = distance;
			}
		}
		if (onPlayhead && mouse.y < min.y) {
			timelineDrag = TimelineDrag::Playhead;
		} else if (hitKey < curve.keys.size()) {
			auto selected = std::lower_bound(timelineSelectedKeys.begin(), timelineSelectedKeys.end(), hitKey);
			const bool alreadySelected = selected != timelineSelectedKeys.end() && *selected == hitKey;
			if (ImGui::GetIO().KeyShift) {
				if (alreadySelected) timelineSelectedKeys.erase(selected);
				else timelineSelectedKeys.insert(selected, hitKey);
			} else {
				if (!alreadySelected) timelineSelectedKeys.assign(1, hitKey);
				timelineDrag = TimelineDrag::Keys;
			}
		} else if (const auto handle = pickHandle(); handle != TimelineDrag::None) {
			timelineDrag = handle;
		} else if (onPlayhead) {
			timelineDrag = TimelineDrag::Playhead;
		} else if (onPlot) {
			timelineSelectedKeys.clear();
			timelineDrag = TimelineDrag::SelectionBox;
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && curve.keys.size() < FloatTimeline::maximumKeys) {
				const double time = toTime(mouse.x);
				const auto insert = std::lower_bound(curve.keys.begin(), curve.keys.end(), time,
					[](const FloatTimeline::Key &key, double time) { return key.time < time; });
				const bool separatedBefore = insert == curve.keys.begin() || time - (insert - 1)->time >= FloatTimeline::timeSpacing;
				const bool separatedAfter = insert == curve.keys.end() || insert->time - time >= FloatTimeline::timeSpacing;
				if (separatedBefore && separatedAfter) {
					const auto key = curve.keys.insert(insert, {time, std::clamp(toValue(mouse.y), editMin, editMax)});
					const auto index = static_cast<std::size_t>(key - curve.keys.begin());
					curve.makeBezier(index);
					timelineSelectedKeys.push_back(index);
					timelineDrag = TimelineDrag::Keys;
					timelineEdited();
				}
			}
		}

		if (timelineDrag == TimelineDrag::Keys) {
			timelineDragKeyPositions.clear();
			for (const auto index : timelineSelectedKeys)
				timelineDragKeyPositions.emplace_back(curve.keys[index].time, curve.keys[index].value);
		}
	}

	ImVec2 boxMin, boxMax;
	bool showSelectionBox = false;
	if (timelineDrag == TimelineDrag::SelectionBox &&
		(ImGui::IsMouseDragging(ImGuiMouseButton_Left) || ImGui::IsMouseReleased(ImGuiMouseButton_Left))) {
		const ImVec2 end(std::clamp(mouse.x, min.x, max.x), std::clamp(mouse.y, min.y, max.y));
		boxMin = ImVec2(std::min(end.x, timelineDragOrigin.x), std::min(end.y, timelineDragOrigin.y));
		boxMax = ImVec2(std::max(end.x, timelineDragOrigin.x), std::max(end.y, timelineDragOrigin.y));
		showSelectionBox = boxMax.x > boxMin.x || boxMax.y > boxMin.y;
		if (showSelectionBox) {
			timelineSelectedKeys.clear();
			for (std::size_t i = 0; i < curve.keys.size(); ++i) {
				const auto &key = curve.keys[i];
				const ImVec2 point = toScreen(key.time, key.value);
				if (point.x >= boxMin.x && point.x <= boxMax.x && point.y >= boxMin.y && point.y <= boxMax.y)
					timelineSelectedKeys.push_back(i);
			}
		}
	}
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) timelineDrag = TimelineDrag::None;

	if (!playing && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
		if (timelineDrag == TimelineDrag::Playhead) {
			timelinePreviewTime = toTime(mouse.x);
			timelinePositions[timelineParameter] = timelinePreviewTime;
		} else if (timelineDrag == TimelineDrag::Keys) {
			// Clamp a shared offset against unselected neighbors and the value range.
			double earliest = -curve.duration, latest = curve.duration;
			double lowest = -FloatTimeline::maximumTangentValue, highest = FloatTimeline::maximumTangentValue;
			for (std::size_t i = 0; i < timelineSelectedKeys.size(); ++i) {
				const auto index = timelineSelectedKeys[i];
				const auto &original = timelineDragKeyPositions[i];
				if (!index) earliest = std::max(earliest, -original.x);
				else if (!i || timelineSelectedKeys[i - 1] + 1 != index)
					earliest = std::max(earliest, std::min(0.0, curve.keys[index - 1].time + FloatTimeline::timeSpacing - original.x));
				if (index + 1 == curve.keys.size()) latest = std::min(latest, curve.duration - original.x);
				else if (i + 1 == timelineSelectedKeys.size() || timelineSelectedKeys[i + 1] != index + 1)
					latest = std::min(latest, std::max(0.0, curve.keys[index + 1].time - FloatTimeline::timeSpacing - original.x));
				lowest = std::max(lowest, std::min(0.0, editMin - original.y));
				highest = std::min(highest, std::max(0.0, editMax - original.y));
			}
			const double timeDelta = std::clamp(toTime(mouse.x) - toTime(timelineDragOrigin.x), earliest, latest);
			const double valueDelta = std::clamp(toValue(mouse.y) - toValue(timelineDragOrigin.y), lowest, highest);
			for (std::size_t i = 0; i < timelineSelectedKeys.size(); ++i) {
				auto &key = curve.keys[timelineSelectedKeys[i]];
				key.time = std::clamp(timelineDragKeyPositions[i].x + timeDelta, 0.0, curve.duration);
				key.value = std::clamp(timelineDragKeyPositions[i].y + valueDelta, -FloatTimeline::maximumValue, FloatTimeline::maximumValue);
			}
			timelineEdited();
		} else if (timelineDrag == TimelineDrag::IncomingHandle || timelineDrag == TimelineDrag::OutgoingHandle) {
			const auto index = timelineDragHandleKey;
			const bool incoming = timelineDrag == TimelineDrag::IncomingHandle;
			const auto &key = curve.keys[index];
			const auto &neighbor = curve.keys[incoming ? index - 1 : index + 1];
			const double span = std::abs(neighbor.time - key.time);
			const double direction = incoming ? -1 : 1;
			const double distance = std::clamp((toTime(mouse.x) - key.time) * direction, span * .00001, span);
			const double offset = std::clamp(toValue(mouse.y) - key.value,
				-FloatTimeline::maximumTangentValue, FloatTimeline::maximumTangentValue);
			curve.setTangent(index, incoming, {distance, offset});
			timelineEdited();
		}
	}

	auto *draw = ImGui::GetWindowDrawList();
	const ImU32 grid = ImGui::GetColorU32(ImGuiCol_Text, .13f);
	const ImU32 minorGrid = ImGui::GetColorU32(ImGuiCol_Text, .055f);
	const ImU32 labels = ImGui::GetColorU32(ImGuiCol_TextDisabled);
	const ImU32 curveColor = ImGui::GetColorU32(ImGuiCol_SliderGrabActive);
	const ImU32 keysColor = ImGui::GetColorU32(ImGuiCol_Text);
	const ImU32 cursorColor = ImGui::GetColorU32(playing ? ImGuiCol_PlotHistogram : ImGuiCol_Text, playing ? 1.f : .7f);
	const float rounding = ImGui::GetStyle().FrameRounding;
	draw->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), rounding);
	// Value ticks use the parameter limits even when the graph extends beyond them.
	const double tickMin = bounded ? editMin : valueMin;
	const double tickMax = bounded ? editMax : valueMax;
	for (int i = 1; i < 8; i += 2) {
		const float fraction = i / 8.f;
		const float x = std::lerp(min.x, max.x, fraction);
		const float y = toScreen(0, std::lerp(tickMin, tickMax, double(fraction))).y;
		draw->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), minorGrid);
		if (y >= min.y && y <= max.y) draw->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), minorGrid);
	}
	char tick[32];
	for (int i = 0; i <= 4; ++i) {
		const double fraction = i * .25;
		const double value = std::lerp(tickMin, tickMax, fraction);
		const double time = curve.duration * fraction;
		const auto point = toScreen(time, value);
		const bool interiorTick = i > 0 && i < 4;
		if (interiorTick) draw->AddLine(ImVec2(point.x, min.y), ImVec2(point.x, max.y), grid);
		if (point.y >= min.y - .5f && point.y <= max.y + .5f) {
			if (bounded || interiorTick) draw->AddLine(ImVec2(min.x, point.y), ImVec2(max.x, point.y), grid);
			std::snprintf(tick, sizeof(tick), "%.4g", value);
			draw->AddText(ImVec2(std::max(canvas.x, min.x - font * .48f - ImGui::CalcTextSize(tick).x),
				point.y - font * .5f), labels, tick);
		}
		std::snprintf(tick, sizeof(tick), "%.4gs", time);
		const float textWidth = ImGui::CalcTextSize(tick).x;
		const float tickX = std::clamp(point.x - textWidth * .5f, canvas.x, std::max(canvas.x, canvas.x + size.x - textWidth));
		draw->AddText(ImVec2(tickX, max.y + font * .28f), labels, tick);
	}

	draw->AddRect(min, max, grid, rounding);
	draw->PushClipRect(ImVec2(min.x - 1, min.y - 1), ImVec2(max.x + 1, max.y + 1), true);
	const auto &first = curve.keys.front();
	const auto &last = curve.keys.back();
	draw->AddLine(toScreen(0, first.value), toScreen(first.time, first.value), curveColor, 2);
	for (std::size_t i = 1; i < curve.keys.size(); ++i) {
		const auto &left = curve.keys[i - 1], &right = curve.keys[i];
		ImVec2 from = toScreen(left.time, left.value);
		if (left.interpolation == FloatTimeline::Interpolation::Hold) {
			const auto corner = toScreen(right.time, left.value);
			draw->AddLine(from, corner, curveColor, 2);
			draw->AddLine(corner, toScreen(right.time, right.value), curveColor, 2);
		} else {
			const int steps = curve.isBezierSegment(i - 1) ?
				std::clamp(static_cast<int>((right.time - left.time) / curve.duration * (max.x - min.x) / 5), 2, 80) : 1;
			for (int j = 1; j <= steps; ++j) {
				const double time = std::lerp(left.time, right.time, double(j) / steps);
				const auto to = toScreen(time, curve.sample(time));
				draw->AddLine(from, to, curveColor, 2);
				from = to;
			}
		}
	}
	draw->AddLine(toScreen(last.time, last.value), toScreen(curve.duration, last.value), curveColor, 2);
	for (const auto index : timelineSelectedKeys) {
		if (!isBezier(index)) continue;
		const auto &key = curve.keys[index];
		const auto center = toScreen(key.time, key.value);
		const auto drawHandle = [&](bool incoming) {
			const auto handle = handlePosition(index, incoming);
			draw->AddLine(center, handle, labels);
			draw->AddCircle(handle, font * .24f, keysColor);
		};
		if (hasIncoming(index)) drawHandle(true);
		if (hasOutgoing(index)) drawHandle(false);
	}
	if (showSelectionBox) {
		draw->AddRectFilled(boxMin, boxMax, ImGui::GetColorU32(ImGuiCol_SliderGrabActive, .16f));
		draw->AddRect(boxMin, boxMax, curveColor);
	}
	for (std::size_t i = 0; i < curve.keys.size(); ++i) {
		const auto &key = curve.keys[i];
		const ImVec2 point = toScreen(key.time, key.value);
		const bool selected = std::binary_search(timelineSelectedKeys.begin(), timelineSelectedKeys.end(), i);
		const float radius = font * (selected ? .32f : .23f);
		const ImU32 color = selected ? curveColor : keysColor;
		switch (key.interpolation) {
			case FloatTimeline::Interpolation::Hold:
				draw->AddRectFilled(ImVec2(point.x - radius, point.y - radius), ImVec2(point.x + radius, point.y + radius), color);
				break;
			case FloatTimeline::Interpolation::Linear:
				draw->AddQuadFilled(ImVec2(point.x, point.y - radius), ImVec2(point.x + radius, point.y),
					ImVec2(point.x, point.y + radius), ImVec2(point.x - radius, point.y), color);
				break;
			case FloatTimeline::Interpolation::Bezier:
				draw->AddCircleFilled(point, radius, color);
				break;
		}
	}
	const double value = curve.sample(timelinePreviewTime);
	const float playhead = toScreen(timelinePreviewTime, value).x;
	draw->AddLine(ImVec2(playhead, min.y), ImVec2(playhead, max.y), cursorColor);
	draw->PopClipRect();
	const float marker = font * .25f;
	draw->AddTriangleFilled(ImVec2(playhead - marker, min.y - marker), ImVec2(playhead + marker, min.y - marker),
		ImVec2(playhead, min.y + marker), cursorColor);
	ImGui::TextColored(ImGui::GetStyleColorVec4(playing ? ImGuiCol_PlotHistogram : ImGuiCol_TextDisabled),
		"%s  %.4f s", playing ? "Playing" : "Preview", timelinePreviewTime);
	ImGui::SameLine(0.f, font);
	ImGui::Text("Value  %.5g", std::clamp(value, editMin, editMax));
	if (!timelineFileError.empty() || !timelineOperationError.empty()) {
		ImGui::SameLine(0.f, font);
		ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_PlotHistogram), "Timeline file error");
		if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) {
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + font * 32.f);
			if (!timelineFileError.empty()) ImGui::TextUnformatted(timelineFileError.c_str());
			if (!timelineOperationError.empty()) ImGui::TextUnformatted(timelineOperationError.c_str());
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}
	ImGui::Separator();

	const float fileButtonsY = ImGui::GetCursorPosY() + inspectorHeight;
	ImGui::BeginDisabled(playing);
	if (timelineSelectedKeys.size() == 1) {
		const auto index = timelineSelectedKeys.front();
		auto &key = curve.keys[index];
		double time = key.time, keyValue = key.value;
		ImGui::SetNextItemWidth(font * 5);
		const bool timeEdited = ImGui::InputDouble("Time (s)", &time, 0, 0, "%.6g");
		ImGui::SameLine();
		ImGui::SetNextItemWidth(font * 5);
		const bool valueEdited = ImGui::InputDouble("Value", &keyValue, 0, 0, "%.6g");
		if ((timeEdited || valueEdited) && std::isfinite(time) && std::isfinite(keyValue)) {
			moveKey(index, time, keyValue);
			timelineEdited();
		}
	}
	if (!timelineSelectedKeys.empty()) {
		using Interpolation = FloatTimeline::Interpolation;
		const auto firstMode = curve.keys[timelineSelectedKeys.front()].interpolation;
		const bool uniform = std::all_of(timelineSelectedKeys.begin(), timelineSelectedKeys.end(),
			[&](std::size_t index) { return curve.keys[index].interpolation == firstMode; });
		const char *const labels[] = {"Hold", "Linear", "Bézier"};
		ImGui::SetNextItemWidth(font * 7);
		if (ImGui::BeginCombo("Interpolation", uniform ? labels[static_cast<int>(firstMode)] : "Mixed")) {
			for (int mode = 0; mode < IM_ARRAYSIZE(labels); ++mode) {
				const auto interpolation = static_cast<Interpolation>(mode);
				const bool selected = uniform && interpolation == firstMode;
				if (ImGui::Selectable(labels[mode], selected) && !selected) {
					for (const auto index : timelineSelectedKeys) {
						auto &key = curve.keys[index];
						if (key.interpolation == interpolation) continue;
						if (interpolation == Interpolation::Bezier) curve.makeBezier(index);
						else {
							key.interpolation = interpolation;
							key.incoming = {};
							key.outgoing = {};
						}
					}
					timelineEdited();
				}
				if (selected) ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}
		const auto index = timelineSelectedKeys.front();
		if (timelineSelectedKeys.size() == 1 && hasIncoming(index) && hasOutgoing(index)) {
			auto &key = curve.keys[index];
			ImGui::SameLine();
			if (ImGui::Checkbox("Link handles", &key.linked)) {
				if (key.linked) curve.setTangent(index, false, key.outgoing);
				timelineEdited();
			}
		}
		if (timelineSelectedKeys.size() > 1) {
			ImGui::SameLine();
			ImGui::TextDisabled("%zu selected", timelineSelectedKeys.size());
			if (timelineSelectedKeys.size() == curve.keys.size() && ImGui::IsItemHovered())
				ImGui::SetTooltip("A timeline needs at least one keyframe. Select fewer to delete.");
		}
	} else {
		ImGui::TextUnformatted("Drag to select keyframes or double-click to add one.");
	}
	ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), fileButtonsY));
	if (ImGui::Button("Replace from File…")) {
		timelineOperationError.clear();
		importFloatTimeline(curve);
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Export…")) {
		timelineOperationError.clear();
		exportFloatTimeline(curve);
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(playing);
	if (ImGui::Button("Remove Timeline…")) ImGui::OpenPopup("Remove Timeline");
	if (ImGui::BeginPopupModal("Remove Timeline", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextUnformatted("Remove this parameter’s saved timeline?");
		if (ImGui::Button("Remove")) {
			tracks.erase(track);
			stopTimeline(timelineParameter);
			timelineSelectedKeys.clear();
			timelineEdited();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::EndDisabled();
	if (!timelineOpen) timelineDrag = TimelineDrag::None;
	ImGui::End();
}

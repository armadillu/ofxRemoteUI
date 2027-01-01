#include "ofxRemoteUIImGuiStyle.h"
#include "ofApp.h"
#include "ofAppImGuiHelpers.h"
#include "imgui.h"
#include "ofxXmlSettings.h"
#include "NativeMacMenu.h"
#include "NativeMacFileOpen.h"
#include "ClientPaths.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstring>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <thread>

namespace {
using namespace ofAppImGuiHelpers;
ofApp *activeApp = nullptr;

int refreshRateForWindow(GLFWwindow *window) {
	if (!window) return 0;
	int x = 0, y = 0, width = 0, height = 0;
	glfwGetWindowPos(window, &x, &y);
	glfwGetWindowSize(window, &width, &height);
	if (width <= 0 || height <= 0) return 0;
	int count = 0;
	GLFWmonitor **monitors = glfwGetMonitors(&count);
	std::int64_t bestArea = 0;
	int rate = 0;
	for (int i = 0; i < count; ++i) {
		const GLFWvidmode *mode = glfwGetVideoMode(monitors[i]);
		if (!mode || mode->width <= 0 || mode->height <= 0 || mode->refreshRate <= 0) continue;
		int monitorX = 0, monitorY = 0;
		glfwGetMonitorPos(monitors[i], &monitorX, &monitorY);
		const std::int64_t left = std::max<std::int64_t>(x, monitorX);
		const std::int64_t top = std::max<std::int64_t>(y, monitorY);
		const std::int64_t right = std::min<std::int64_t>(std::int64_t(x) + width, std::int64_t(monitorX) + mode->width);
		const std::int64_t bottom = std::min<std::int64_t>(std::int64_t(y) + height, std::int64_t(monitorY) + mode->height);
		const std::int64_t area = std::max<std::int64_t>(0, right - left) * std::max<std::int64_t>(0, bottom - top);
		if (area > bestArea) { bestArea = area; rate = mode->refreshRate; }
	}
	return rate;
}


}

void ofApp::setup() {
#ifndef _WIN32
	std::signal(SIGPIPE, SIG_IGN);
#endif
#ifdef TARGET_OSX
	const auto bundledDataPath = ofFilePath::getCurrentExeDirFS() / "../Resources/data";
	std::error_code dataPathError;
	if (of::filesystem::is_directory(bundledDataPath, dataPathError)) {
		ofSetDataPathRoot(ofFilePath::addTrailingSlash(of::filesystem::absolute(bundledDataPath).lexically_normal()));
	}
#endif
	ofSetFrameRate(0); // The client paces frames without openFrameworks' busy-waiting limiter.
	lastActivity = std::chrono::steady_clock::now();
	ofSetEscapeQuitsApp(false);
	ofSetVerticalSync(false);
	ofSetBackgroundAuto(true);
	activeApp = this;
	client.setVerbose(false);
	client.setCallback(&ofApp::clientCallback);
	updateLocalHostAddress();
	loadPreferences();
	loadCollapsedGroups();
	loadSlots();
	loadFloatTimelines();
	if (!gui.setup()) {
		status = "ImGui GLFW/OpenGL initialization failed";
		ofLogError("ofApp") << status;
		return;
	}
	applyWindowColor(windowColor);
	applyWindowOpacity();
	setAlwaysOnTop(alwaysOnTop);
	controllers.setup();
	#ifdef TARGET_OSX
	NativeMacMenu::setup([this](NativeMacMenu::Command command) {
		invalidateView();
		switch (command) {
			case NativeMacMenu::LoadSlot1:
			case NativeMacMenu::LoadSlot2:
			case NativeMacMenu::LoadSlot3:
			case NativeMacMenu::LoadSlot4:
			case NativeMacMenu::LoadSlot5:
			case NativeMacMenu::LoadSlot6:
			case NativeMacMenu::LoadSlot7: {
				const int index = command - NativeMacMenu::LoadSlot1;
				if (recallableSlots()[index]) useSlot(index);
				break;
			}
			case NativeMacMenu::Connect: connectTo(hostBuffer, portBuffer); break;
			case NativeMacMenu::Undo: replayEdit(false); break;
			case NativeMacMenu::Redo: replayEdit(true); break;
			case NativeMacMenu::Refresh: client.requestCompleteUpdate(); break;
			case NativeMacMenu::Save: client.saveCurrentStateToDefaultXML(); break;
			case NativeMacMenu::RestoreLaunch: restoreValues(false); break;
			case NativeMacMenu::RestoreDefaults: restoreValues(true); break;
			case NativeMacMenu::OpenLocal: choosePresetFile(); break;
			case NativeMacMenu::CopyValues: glfwSetClipboardString(glfwGetCurrentContext(), client.getValuesAsString().c_str()); break;
			case NativeMacMenu::PasteValues: { const char *v = glfwGetClipboardString(glfwGetCurrentContext()); if (v) applyClipboardValues(v); break; }
			case NativeMacMenu::BlinkMidi: blinkBoundParameters(true); break;
			case NativeMacMenu::BlinkUsb: blinkBoundParameters(false); break;
			case NativeMacMenu::ToggleAllGroups: toggleAllGroups(); break;
			case NativeMacMenu::RemoveAllWatches: client.removeAllParamWatches(); break;
			case NativeMacMenu::HighlightChanged: highlightChangesSinceLoad = !highlightChangesSinceLoad; savePreferences(); break;
			case NativeMacMenu::ActivityPanel: showLogPanel = !showLogPanel; break;
			case NativeMacMenu::ServerLogPanel: showServerLogPanel = !showServerLogPanel; break;
			case NativeMacMenu::RemixPanel: showRemix = !showRemix; break;
			case NativeMacMenu::PreferencesPanel: showSettings = !showSettings; break;
			case NativeMacMenu::PlayAllTimelines: controlAllTimelines(TimelineTransport::Play); break;
			case NativeMacMenu::PauseAllTimelines: controlAllTimelines(TimelineTransport::Pause); break;
			case NativeMacMenu::RestartAllTimelines: controlAllTimelines(TimelineTransport::Restart); break;
			case NativeMacMenu::AboutPanel: break;
			case NativeMacMenu::BindingsPanel:
				showBindings = !showBindings;
				if (showBindings) { bindingServerFilter.clear(); focusBindings = true; }
				break;
			case NativeMacMenu::ImGuiDemoPanel: showImGuiDemo = true; break;
			case NativeMacMenu::StyleEditorPanel: showStyleEditor = true; break;
			case NativeMacMenu::MetricsDebuggerPanel: showMetricsWindow = true; break;
		}
	});
	#endif
	appHadFocus = gui.hasFocus();
	connectTo(host, port);
}

void ofApp::update() {

	const float dt = ofGetLastFrameTime();
	monitorRefreshPoll += dt;
	if (monitorRefreshPoll >= .5f) {
		monitorRefreshPoll = 0.f;
		auto *window = static_cast<GLFWwindow *>(ofGetWindowPtr()->getWindowContext());
		const int reportedRate = refreshRateForWindow(window);
		const int rate = reportedRate > 0 ? reportedRate : 60;
		monitorFrameRate = rate;
	}
	const bool wasConnected = client.isReadyToSend();
	client.update(dt);
	const auto changedParams = client.getChangedParamsList();
	if (!changedParams.empty()) invalidateView();
	for (const auto &name : changedParams) {
		client.markParamModifiedNow(name);
		updateChangedParameter(name);
	}
	#ifdef TARGET_OSX
	for (const auto &path : NativeMacFileOpen::takePending()) {
		if (ofToLower(ofFilePath::getFileExt(path)) == "ctrlbind") importControllerBindings(path);
		else queuePresetFile(path);
	}
	#endif
	if (receivedFullSync && client.isReadyToSend() && !pendingPresetFiles.empty()) {
		auto files = std::move(pendingPresetFiles);
		pendingPresetFiles.clear();
		for (const auto &path : files) importPresetFile(path);
	}
	if (wasConnected && !client.isReadyToSend()) {
		invalidateView();
		clearConnectionView();
		if (status != "Disconnected") {
			status = "Disconnected";
			appendLog("Connection lost");
		}
	}
	const bool appFocused = gui.hasFocus();
	if (appFocused && !appHadFocus) {
		invalidateView();
		if (!client.isReadyToSend() && !lastConnectedHost.empty()) {
			ofLogNotice("ofxRemoteUIClient") << "Reconnecting on focus to " << lastConnectedHost << ":" << lastConnectedPort;
			connectTo(lastConnectedHost, lastConnectedPort);
		}
	}
	appHadFocus = appFocused;
	client.updateAutoDiscovery(dt);
	if (continuousRefresh && client.ready()) {
		continuousRefreshTimer += dt;
		if (continuousRefreshTimer >= 1.0f) {
			client.requestUnacknowledgedUpdate();
			continuousRefreshTimer = 0.0f;
		}
	}
	if (diffHighlightUntil > 0.0f && ofGetElapsedTimef() >= diffHighlightUntil) { diffParams.clear(); diffHighlightUntil = 0.0f; invalidateView(); }
	if (missingPresetWarningUntil > 0.f && ofGetElapsedTimef() >= missingPresetWarningUntil) { missingPresetParams.clear(); missingPresetWarningUntil = 0.f; invalidateView(); }
	if (boundBlinkUntil > 0.0f && ofGetElapsedTimef() >= boundBlinkUntil) { blinkingBoundParams.clear(); boundBlinkUntil = 0.0f; invalidateView(); }
	updateControllers(dt);
	#ifdef TARGET_OSX
	const bool historyEnabled = canReplay();
	NativeMacMenu::update(client.isReadyToSend(), showLogPanel, showServerLogPanel, showSettings, showBindings, highlightChangesSinceLoad,
		historyEnabled && !undoStack.empty(), historyEnabled && !redoStack.empty());
	const auto timelineMenu = timelineMenuState();
	NativeMacMenu::updateTimeline(timelineMenu.canPlay, timelineMenu.canPause, timelineMenu.canRestart);
	NativeMacMenu::updateSlots(recallableSlots(), showRemix);
	#endif
	using Clock = std::chrono::steady_clock;
	const auto now = Clock::now();
	updateFloatTimelines(now);
	if (timelinesDirty && now >= timelineSaveAfter) saveFloatTimelines();
	const bool inactive = playingTimelines.empty() && now - lastActivity >= std::chrono::seconds(1);
	const bool monitoringControllers = !controllers.bindings.empty() || controllers.learning.has_value();
	const int targetRate = !inactive ? monitorFrameRate : std::min(monitorFrameRate, monitoringControllers ? 60 : 15);
	const auto interval = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / targetRate));
	if (targetRate != pacedFrameRate || frameDeadline.time_since_epoch().count() == 0 || now > frameDeadline + interval) {
		pacedFrameRate = targetRate;
		frameDeadline = now;
	}
	std::this_thread::sleep_until(frameDeadline);
	frameDeadline += interval;
}

void ofApp::drawMenuBar() {
	#ifndef TARGET_OSX
	const bool menuConnected = client.isReadyToSend();
	const ImGuiInputFlags menuShortcutFlags = ImGuiInputFlags_RouteGlobal;
	const bool historyEnabled = canReplay();
	const auto timelineMenu = timelineMenuState();
	constexpr ImGuiKeyChord timelineMods = ImGuiMod_Ctrl | ImGuiMod_Alt;
	if (ImGui::Shortcut(timelineMods | ImGuiKey_P, menuShortcutFlags) && timelineMenu.canPlay)
		controlAllTimelines(TimelineTransport::Play);
	if (ImGui::Shortcut(timelineMods | ImGuiKey_U, menuShortcutFlags) && timelineMenu.canPause)
		controlAllTimelines(TimelineTransport::Pause);
	if (ImGui::Shortcut(timelineMods | ImGuiKey_R, menuShortcutFlags) && timelineMenu.canRestart)
		controlAllTimelines(TimelineTransport::Restart);
	if (historyEnabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, menuShortcutFlags)) replayEdit(false);
	if (historyEnabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, menuShortcutFlags)) replayEdit(true);
	if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_K, menuShortcutFlags)) connectTo(hostBuffer, portBuffer);
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, menuShortcutFlags)) client.requestCompleteUpdate();
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, menuShortcutFlags)) client.saveCurrentStateToDefaultXML();
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_R, menuShortcutFlags)) restoreValues(false);
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_R, menuShortcutFlags)) restoreValues(true);
	if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, menuShortcutFlags)) choosePresetFile();
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_C, menuShortcutFlags)) glfwSetClipboardString(glfwGetCurrentContext(), client.getValuesAsString().c_str());
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_V, menuShortcutFlags)) { const char *v = glfwGetClipboardString(glfwGetCurrentContext()); if (v) applyClipboardValues(v); }
	if (menuConnected && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_G, menuShortcutFlags)) toggleAllGroups();
	const auto slotEnabled = recallableSlots();
	for (int i = 0; i < slotCount; ++i) {
		const auto key = static_cast<ImGuiKey>(ImGuiKey_1 + i);
		if (slotEnabled[i] && ImGui::Shortcut(ImGuiMod_Ctrl | key, menuShortcutFlags)) useSlot(i);
	}
	if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_B, menuShortcutFlags)) { showBindings = true; bindingServerFilter.clear(); focusBindings = true; }
	if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Comma, menuShortcutFlags)) showSettings = !showSettings;
	if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, menuShortcutFlags)) ofExit();

	const float menuScale = parameterFontScale(rowHeight);
	const ImGuiStyle &menuBaseStyle = ImGui::GetStyle();
	const ImVec4 windowBg = menuBaseStyle.Colors[ImGuiCol_WindowBg];
	const ImVec4 menuBarBg = ofxRemoteUIImGuiStyle::menuBarColor(windowBg);
	const ImVec4 menuPopupBg = menuBaseStyle.Colors[ImGuiCol_PopupBg];
	ImGui::PushFont(nullptr, menuBaseStyle.FontSizeBase * menuScale);
	ImGui::PushStyleColor(ImGuiCol_MenuBarBg, menuBarBg);
	ImGui::PushStyleColor(ImGuiCol_PopupBg, menuPopupBg);
	ImGui::PushStyleColor(ImGuiCol_Border, ofxRemoteUIImGuiStyle::menuBorderColor(menuPopupBg));
	if (ImGui::BeginMainMenuBar()) {
		if (ImGui::BeginMenu("File")) {
			if (ImGui::MenuItem("Open Local Preset...", "Ctrl+O")) choosePresetFile();
			ImGui::Separator();
			if (ImGui::MenuItem("Quit", "Ctrl+Q")) ofExit();
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("RemoteUI")) {
			if (ImGui::MenuItem("Connect", "Ctrl+K")) connectTo(hostBuffer, portBuffer);
			ImGui::Separator();
			if (ImGui::MenuItem("Undo Parameter Edit", "Ctrl+Z", false, historyEnabled && !undoStack.empty())) replayEdit(false);
			if (ImGui::MenuItem("Redo Parameter Edit", "Ctrl+Shift+Z", false, historyEnabled && !redoStack.empty())) replayEdit(true);
			ImGui::Separator();
			if (ImGui::MenuItem("Refresh Parameters", "Ctrl+Shift+S", false, menuConnected)) client.requestCompleteUpdate();
			if (ImGui::MenuItem("Save Current Values to Server", "Ctrl+S", false, menuConnected)) client.saveCurrentStateToDefaultXML();
			if (ImGui::MenuItem("Restore Launch Values", "Ctrl+R", false, menuConnected)) restoreValues(false);
			if (ImGui::MenuItem("Restore Code Defaults", "Ctrl+Shift+R", false, menuConnected)) restoreValues(true);
			if (ImGui::BeginMenu("Load Temporary Slot")) {
				for (int i = 0; i < slotCount; ++i) {
					const auto number = ofToString(i + 1);
					if (ImGui::MenuItem(("Slot " + number).c_str(), ("Ctrl+" + number).c_str(), false, slotEnabled[i])) useSlot(i);
				}
				ImGui::EndMenu();
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Copy Parameter Values", "Ctrl+Shift+C", false, menuConnected)) glfwSetClipboardString(glfwGetCurrentContext(), client.getValuesAsString().c_str());
			if (ImGui::MenuItem("Paste Parameter Values", "Ctrl+Shift+V", false, menuConnected)) { const char *v = glfwGetClipboardString(glfwGetCurrentContext()); if (v) applyClipboardValues(v); }
			if (ImGui::MenuItem("Highlight Changes Since Connection", nullptr, &highlightChangesSinceLoad, menuConnected)) savePreferences();
			if (ImGui::MenuItem("Collapse / Expand All Groups", "Ctrl+Shift+G", false, menuConnected)) toggleAllGroups();
			if (ImGui::MenuItem("Remove All Watches", nullptr, false, menuConnected)) client.removeAllParamWatches();
			ImGui::Separator();
			if (ImGui::MenuItem("Blink MIDI-Bound Parameters", nullptr, false, menuConnected)) blinkBoundParameters(true);
			if (ImGui::MenuItem("Blink USB Controller-Bound Parameters", nullptr, false, menuConnected)) blinkBoundParameters(false);
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Timeline")) {
			if (ImGui::MenuItem("Play All", "Ctrl+Alt+P", false, timelineMenu.canPlay))
				controlAllTimelines(TimelineTransport::Play);
			if (ImGui::MenuItem("Pause All", "Ctrl+Alt+U", false, timelineMenu.canPause))
				controlAllTimelines(TimelineTransport::Pause);
			if (ImGui::MenuItem("Restart All", "Ctrl+Alt+R", false, timelineMenu.canRestart))
				controlAllTimelines(TimelineTransport::Restart);
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Windows")) {
			ImGui::MenuItem("Action Log", nullptr, &showLogPanel);
			ImGui::MenuItem("Server Log", nullptr, &showServerLogPanel);
			if (ImGui::MenuItem("Controller Bindings", "Ctrl+B")) { showBindings = true; bindingServerFilter.clear(); focusBindings = true; }
			ImGui::MenuItem("Remix Mode", nullptr, &showRemix);
			ImGui::MenuItem("Settings", "Ctrl+,", &showSettings);
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Developer")) {
			if (ImGui::MenuItem("ImGui Demo")) showImGuiDemo = true;
			if (ImGui::MenuItem("ImGui Style Editor")) showStyleEditor = true;
			if (ImGui::MenuItem("Metrics / Debugger")) showMetricsWindow = true;
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu("Help")) {
			if (ImGui::MenuItem("About ofxRemoteUI")) showAbout = true;
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}
	ImGui::PopStyleColor(3);
	ImGui::PopFont();
	#endif
}


ofApp::ViewRenderMode ofApp::prepareViewRender() {
	if (!gui.isSetup()) return ViewRenderMode::Skip;
	auto *window = static_cast<GLFWwindow *>(ofGetWindowPtr()->getWindowContext());
	int width = 0, height = 0;
	if (window) glfwGetFramebufferSize(window, &width, &height);
	if (width <= 0 || height <= 0) return ViewRenderMode::Skip;
	const auto now = std::chrono::steady_clock::now();
	const bool detachedWindows = ImGui::GetPlatformIO().Viewports.Size > 1;
	const bool recentlyActive = now - lastActivity < std::chrono::seconds(1);
	// Active frames are already redrawn, so draw them straight to the window.
	// The first inactive frame rebuilds the cache before it can be reused.
	const bool renderDirectly = recentlyActive || detachedWindows || !playingTimelines.empty();
	if (!renderDirectly && (!cachedView.isAllocated() || cachedView.getWidth() != width || cachedView.getHeight() != height)) {
		ofFboSettings settings;
		settings.width = width;
		settings.height = height;
		settings.internalformat = GL_RGBA8;
		settings.useDepth = false;
		settings.useStencil = false;
		cachedView.allocate(settings);
		viewDirty = true;
	}
	const bool animated = viewHasWatchedParams || !groupToggleTimes.empty() || controllers.learning ||
		!diffParams.empty() || !missingPresetParams.empty() || !blinkingBoundParams.empty() ||
		(highlightChangesSinceLoad && !changedSinceLoad.empty());
	// Periodic frames keep tooltips, caret blinking and other ImGui timers alive.
	const auto refreshInterval = animated ? std::chrono::milliseconds(200) : std::chrono::milliseconds(1000);
	const bool refresh = renderDirectly || viewDirty ||
		now - lastViewRender >= refreshInterval;
	if (!refresh && cachedView.isAllocated()) return ViewRenderMode::ReuseCache;
	viewDirty = false;
	lastViewRender = now;
	viewHasWatchedParams = false;
	return !renderDirectly && cachedView.isAllocated() ? ViewRenderMode::RenderToCache : ViewRenderMode::RenderDirectly;
}

void ofApp::updateViewInteraction() {
	const ImGuiIO &input = ImGui::GetIO();
	bool interacting = input.MouseDelta.x != 0.f || input.MouseDelta.y != 0.f || input.MouseWheel != 0.f || input.MouseWheelH != 0.f || ImGui::IsAnyItemActive();
	for (bool down : input.MouseDown) interacting |= down;
	for (int key = ImGuiKey_Tab; !interacting && key < ImGuiKey_MouseLeft; ++key) interacting = ImGui::IsKeyDown(static_cast<ImGuiKey>(key));
	if (interacting) lastActivity = std::chrono::steady_clock::now();
	if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
		if (dragEdit) {
			if (!sameParameterValue(dragEdit->before, dragEdit->after)) recordEdit({*dragEdit});
			dragEdit.reset();
		}
		if (!activeMouseSlider.empty()) client.sendSliderReleased(activeMouseSlider);
		activeMouseSlider.clear();
		relativeSliderTracking = false;
	}
}

void ofApp::draw() {
	const ViewRenderMode mode = prepareViewRender();
	if (mode == ViewRenderMode::Skip) return;
	if (mode == ViewRenderMode::ReuseCache) {
		ofSetColor(255);
		cachedView.draw(0, ofGetHeight(), ofGetWidth(), -ofGetHeight());
		return;
	}
	const bool cacheFrame = mode == ViewRenderMode::RenderToCache;
	if (cacheFrame) {
		cachedView.begin();
		const ofColor background = ofGetBackgroundColor();
		ofClear(background.r, background.g, background.b, 255);
	}
	gui.begin(scrollWheelGain);
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * parameterFontScale(rowHeight));
	updateViewInteraction();
	if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable) ImGui::DockSpaceOverViewport();
	drawMenuBar();
	const size_t paramCount = drawParameterPanel();
	if (showMetricsWindow) ImGui::ShowMetricsWindow(&showMetricsWindow);
	if (showImGuiDemo) ImGui::ShowDemoWindow(&showImGuiDemo);
	if (showLogPanel) drawLogPanel();
	if (showServerLogPanel) drawServerLogPanel();
	if (showSettings) drawSettingsPanel();
	if (showAbout) drawAboutPanel();
	if (showStyleEditor) {
		ImGui::SetNextWindowSize(ImVec2(500, 600), ImGuiCond_FirstUseEver);
		prepareSecondaryWindow();
		if (ImGui::Begin("ImGui Style Editor", &showStyleEditor, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking)) {
			const ImVec4 before = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
			ImGui::ShowStyleEditor();
			const ImVec4 after = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
			if (before.x != after.x || before.y != after.y || before.z != after.z || before.w != after.w) {
				windowColor[0] = after.x; windowColor[1] = after.y; windowColor[2] = after.z; windowColor[3] = after.w;
				applyWindowColor(windowColor);
			}
		}
		ImGui::End();
	}
	if (showBindings) drawBindingsPanel();
	if (showRemix) drawRemixPanel();
	else if (remixDrag) finishRemix();
	if (timelineOpen) drawFloatTimeline();
	ImGuiViewport *viewport = ImGui::GetMainViewport();
	const float statusScale = parameterFontScale(rowHeight);
	const float padding = std::round(16 * statusScale);
	const float fontSize = std::max(1.f, std::round(ImGui::GetStyle().FontSizeBase * statusScale * .65f));
	ImFont *font = ImGui::GetFont();
	ImVec2 position(viewport->WorkPos.x + padding, viewport->WorkPos.y + viewport->WorkSize.y - padding - fontSize + 2.f);
	ImGui::PushStyleVar(ImGuiStyleVar_Alpha, .3f);
	if (client.isReadyToSend()) {
		const std::string counts = ofToString(paramCount) + " params - " + ofToString(changedSinceLoad.size()) + " modified";
		const float width = font->CalcTextSizeA(fontSize, 100000.f, 0.f, counts.c_str()).x;
		const ImVec2 countPosition(std::round(viewport->WorkPos.x + viewport->WorkSize.x - padding - width), position.y);
		ImGui::GetForegroundDrawList(viewport)->AddText(font, fontSize, countPosition, ImGui::GetColorU32(ImGuiCol_Text), counts.c_str());
	}
	string fps = "fps: " + ofToString(ofGetFrameRate(), 0);
	const float dotRadius = std::max(2.f, std::round(2.5f * statusScale));

	// ImGui uses logical viewport coordinates; openFrameworks may use Retina pixels.
	const float windowScaleX = viewport->Size.x > 0.f ? ofGetWidth() / viewport->Size.x : 1.f;
	const float windowScaleY = viewport->Size.y > 0.f ? ofGetHeight() / viewport->Size.y : 1.f;
	const ImVec2 dotPosition((position.x + dotRadius - viewport->Pos.x) * windowScaleX,
		(position.y + fontSize * .5f - viewport->Pos.y) * windowScaleY);
	position.x += dotRadius * 2.f + std::round(4.f * statusScale);
	ImGui::GetForegroundDrawList(viewport)->AddText(font, fontSize, position, ImGui::GetColorU32(ImGuiCol_Text), fps.c_str());
	ImGui::PopStyleVar();

	ImGui::PopFont();
	gui.end();
	if (minimumWindowWidth != appliedMinimumWidth) {
		auto *window = static_cast<GLFWwindow *>(ofGetWindowPtr()->getWindowContext());
		if (window) {
			appliedMinimumWidth = minimumWindowWidth;
			// GLFW uses logical window coordinates. Cocoa requires both minimum dimensions.
			glfwSetWindowSizeLimits(window, minimumWindowWidth, 300, GLFW_DONT_CARE, GLFW_DONT_CARE);
			int width, height;
			glfwGetWindowSize(window, &width, &height);
			if (width < minimumWindowWidth && !glfwGetWindowMonitor(window))
				glfwSetWindowSize(window, minimumWindowWidth, height);
		}
	}
	if (!cacheFrame) viewDirty = true;
	if (cacheFrame) {
		cachedView.end();
		ofSetColor(255);
		cachedView.draw(0, ofGetHeight(), ofGetWidth(), -ofGetHeight());
	}
	// Draw outside the cached FBO so the dot only appears on freshly rendered frames.
	ofPushView();
	ofSetupScreen();
	ofPushStyle();
	ofFill();
	ofSetColor(255, 150, 0, 128);
	ofDrawCircle(dotPosition.x, dotPosition.y, dotRadius * windowScaleX);
	ofPopStyle();
	ofPopView();
}

void ofApp::exit() {
	timelineDrag = TimelineDrag::None;
	saveSlots();
	saveFloatTimelines();
	controllers.shutdown();
	#ifdef TARGET_OSX
	NativeMacFileOpen::shutdown();
	NativeMacMenu::shutdown();
	#endif
	client.disconnect();
	gui.shutdown();
	savePreferences();
	if (activeApp == this) activeApp = nullptr;
}

void ofApp::clientCallback(RemoteUIClientCallBackArg arg) {
	if (activeApp) activeApp->onClientEvent(arg);
}

void ofApp::onClientEvent(const RemoteUIClientCallBackArg &arg) {
	invalidateView();
	if (arg.action == SERVER_SENT_LOG_LINE) {
		serverLogLines.push_back(ofGetTimestampString("%H:%M:%S") + " >> " + arg.msg);
		if (serverLogLines.size() > 300) serverLogLines.erase(serverLogLines.begin(), serverLogLines.begin() + 50);
		return;
	}
	std::ostringstream line;
	line << (arg.host.empty() ? host : arg.host) << ":" << port << " ";
	switch (arg.action) {
		case SERVER_CONNECTED:
			// Use the OSC peer's IP so hostnames and direct IP connections share slots.
			slotServerIP = arg.host;
			lastConnectedHost = host;
			lastConnectedPort = port;
			status = "Connected";
			line << "Connected";
			break;
		case SERVER_DISCONNECTED:
			clearConnectionView();
			status = "Disconnected";
			line << "Disconnected";
			break;
		case SERVER_SENT_FULL_PARAMS_UPDATE:
			if (!receivedFullSync) captureChangeBaseline();
			receivedFullSync = true;
			lastSyncCount = client.getAllParamNamesList().size();
			lastSyncTime = ofGetElapsedTimef();
			line << "Parameter list synchronized (" << lastSyncCount << " parameters)";
			ofLogNotice("ofxRemoteUIClient") << "Full sync from " << host << ":" << port << ": " << lastSyncCount << " entries";
			status = lastSyncCount == 0 ? "Connected · sync completed with zero parameters" : "Connected";
			if (presetReplyPending) {
				diffParams.clear();
				Edit edit;
				for (const auto &[name, before] : previousParams) {
					if (!client.paramExistsForName(name)) continue;
					const auto after = client.getParamForName(name);
					if (before.type != after.type || sameParameterValue(before, after)) continue;
					edit.push_back({name, before, after});
					if (highlightPresetDiff) diffParams.insert(name);
				}
				recordEdit(std::move(edit));
				previousParams.clear();
				diffHighlightUntil = ofGetElapsedTimef() + presetDiffHighlightDurationSeconds();
				presetReplyPending = false;
			}
			break;
		case SERVER_PRESETS_LIST_UPDATED: line << "Preset list updated"; break;
		case SERVER_REPORTS_MISSING_PARAMS_IN_PRESET:
			missingPresetParams.clear();
			missingPresetParams.insert(arg.paramList.begin(), arg.paramList.end());
			missingPresetWarningUntil = ofGetElapsedTimef() + 5.f;
			lastPresetWarning = arg.msg + " is missing " + ofToString(arg.paramList.size()) + " parameter(s)";
			line << lastPresetWarning;
			break;
		case SERVER_SAVED_PRESET: selectedPreset = arg.msg; line << "Saved preset: " << arg.msg; break;
		case SERVER_DELETED_PRESET: if (selectedPreset == arg.msg) selectedPreset.clear(); line << "Deleted preset: " << arg.msg; break;
		case SERVER_DID_SET_PRESET: line << "Loaded preset: " << arg.msg; break;
		case SERVER_SAVED_GROUP_PRESET: groupPresetSelection[arg.group] = arg.msg; line << "Saved " << arg.group << " preset: " << arg.msg; break;
		case SERVER_DELETED_GROUP_PRESET:
			if (groupPresetSelection[arg.group] == arg.msg) groupPresetSelection[arg.group].clear();
			line << "Deleted " << arg.group << " preset: " << arg.msg; break;
		case SERVER_DID_SET_GROUP_PRESET: line << "Loaded " << arg.group << " preset: " << arg.msg; break;
		case SERVER_CONFIRMED_SAVE:
			captureChangeBaseline();
			line << "Saved current values to server";
			break;
		case SERVER_DID_RESET_TO_XML: line << "Restored launch values"; break;
		case SERVER_DID_RESET_TO_DEFAULTS: line << "Restored code defaults"; break;
		case NEIGHBORS_UPDATED: line << "Server discovery updated"; break;
		case NEIGHBOR_JUST_LAUNCHED_SERVER:
			line << "Server announced: " << arg.msg;
			if (autoConnectToNewServers && !client.isReadyToSend()) {
				updateLocalHostAddress();
				for (const auto &neighbor : client.getNeighbors()){
					if (neighbor.IP == arg.host && neighbor.port == arg.port && (!onlyAutoConnectToLocalHost || isLocalHost(neighbor.IP))) {
						selectNeighbor(neighbor); break;
					}
				}
			}
			break;
		case SERVER_ASKED_TO_REMOVE_PARAM: stopTimeline(arg.msg); changedSinceLoad.erase(arg.msg); line << "Parameter removed: " << arg.msg; break;
		default: line << "RemoteUI event " << (int)arg.action; break;
	}
	if (arg.action != SERVER_SENT_FULL_PARAMS_UPDATE && arg.action != SERVER_PRESETS_LIST_UPDATED &&
		arg.action != NEIGHBORS_UPDATED && arg.action != NEIGHBOR_JUST_LAUNCHED_SERVER)
		appendLog(line.str());
}

void ofApp::appendLog(const std::string &line) {
	logLines.push_back(ofGetTimestampString("%H:%M:%S") + "  " + line);
	if (logLines.size() > 300) logLines.erase(logLines.begin(), logLines.begin() + 50);
	if (autoSavePreferences) savePreferences();
}

void ofApp::connectTo(const std::string &newHost, int newPort) {
	client.disconnect();
	slotServerIP.clear();
	serverLogLines.push_back(ofGetTimestampString("%H:%M:%S") + " >> ## CLIENT CONNECTING ###################");
	host = newHost;
	port = ofClamp(newPort, 1000, 65534);
	portBuffer = port;
	clearConnectionView();
	status = "Connecting…";
	std::strncpy(hostBuffer, host.c_str(), sizeof(hostBuffer) - 1);
	hostBuffer[sizeof(hostBuffer) - 1] = '\0';
	if (!client.setup(host, port)) {
		status = "Could not open OSC client; check reply port " + ofToString(port + 1);
		appendLog(status);
		return;
	}
	client.connect();
	savePreferences();
	appendLog("Connecting to " + host + ":" + ofToString(port));
}

void ofApp::disconnectFromServer() {
	client.disconnect();
	serverLogLines.push_back(ofGetTimestampString("%H:%M:%S") + " >> ## CLIENT DISCONNECTED ###################");
	status = "Disconnected";
	clearConnectionView();
}

void ofApp::clearConnectionView() {
	playingTimelines.clear();
	timelinePositions.clear();
	timelineOpen = false;
	timelineDrag = TimelineDrag::None;
	undoStack.clear();
	redoStack.clear();
	dragEdit.reset();
	remixDrag.reset();
	remixLeft = remixRight = -1;
	remixPosition = 0.f;
	pendingRemixPosition.reset();
	activeMouseSlider.clear();
	relativeSliderTracking = false;
	controllers.learning.reset();
	receivedFullSync = false;
	lastSyncCount = 0;
	lastSyncTime = -1.0f;
	selectedPreset.clear();
	groupPresetSelection.clear();
	previousParams.clear();
	changeBaseline.clear();
	changedSinceLoad.clear();
	diffParams.clear();
	missingPresetParams.clear();
	missingPresetWarningUntil = 0.f;
	diffHighlightUntil = 0.0f;
	blinkingBoundParams.clear();
	boundBlinkUntil = 0.0f;
	groupToggleTimes.clear();
	groupContentHeights.clear();
	presetReplyPending = false;
}

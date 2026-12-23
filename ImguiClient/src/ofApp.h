#pragma once

#include "ofMain.h"
#include "ofxRemoteUIClient.h"
#include "ofxRemoteUIClient_ImGui.h"
#include "ControllerBindings.h"

#include <array>
#include <deque>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <chrono>

class ofApp : public ofBaseApp {
public:
	void setup() override;
	void update() override;
	void draw() override;
	void exit() override;
	void dragEvent(ofDragInfo dragInfo) override;
	void keyPressed(int) override { invalidateView(); }
	void keyReleased(int) override { invalidateView(); }
	void mouseMoved(int, int) override { invalidateView(); }
	void mouseDragged(int, int, int) override { invalidateView(); }
	void mousePressed(int, int, int) override { invalidateView(); }
	void mouseReleased(int, int, int) override { invalidateView(); }
	void mouseScrolled(int, int, float, float) override { invalidateView(); }
	void mouseEntered(int, int) override { invalidateView(); }
	void mouseExited(int, int) override { invalidateView(); }
	void windowResized(int, int) override { invalidateView(); }

private:
	void invalidateView() { viewDirty = true; lastActivity = std::chrono::steady_clock::now(); }
	enum class ViewRenderMode { Skip, ReuseCache, RenderToCache, RenderDirectly };
	ViewRenderMode prepareViewRender();
	void updateViewInteraction();
	ofFbo cachedView;
	bool viewDirty = true;
	bool viewHasWatchedParams = false;
	std::chrono::steady_clock::time_point lastViewRender{};
	static void clientCallback(RemoteUIClientCallBackArg arg);
	void onClientEvent(const RemoteUIClientCallBackArg &arg);
	size_t drawParameterPanel();
	int minimumWindowWidth = 0;
	int appliedMinimumWidth = 0;
	struct Snapshot {
		std::vector<std::pair<std::string, RemoteUIParam>> params;
		std::string clipboardText;
	};
	static constexpr int slotCount = 7;
	std::unordered_map<std::string, std::array<Snapshot, slotCount>> slotsByServer;
	void drawSlots(float cellSize, float gap, size_t paramCount);
	void useSlot(int index);
	void drawMenuBar();
	void drawLogPanel();
	void drawServerLogPanel();
	void drawSettingsPanel();
	void drawAboutPanel();
	void drawBindingsPanel();
	void applyControllerInput(const std::string &name, const ControllerBindings::Input &event);
	void blinkBoundParameters(bool midi);
	void toggleAllGroups();
	void captureChangeBaseline();
	void updateChangedParameter(const std::string &name);
	std::string bindingServer() const;
	void updateLocalHostAddress();
	void drawParameter(const std::string &name);
	void drawGroupHeader(const std::string &name, const RemoteUIParam &param);
	void connectTo(const std::string &host, int port);
	void disconnectFromServer();
	void clearConnectionView();
	struct Change {
		std::string name;
		RemoteUIParam before, after;
	};
	using Edit = std::vector<Change>;
	static constexpr size_t historyLimit = 64;
	std::deque<Edit> undoStack, redoStack;
	std::optional<Change> dragEdit;
	void recordEdit(Edit edit);
	bool canReplay();
	void replayEdit(bool redo);
	void applyHistoryEdit(bool redo, Edit edit);
	void drawParameterHistoryItem(const std::string &name, const RemoteUIParam &current, bool redo);
	void sendEditedParam(const std::string &name, const RemoteUIParam &param);
	void sendParameterValue(const std::string &name, const RemoteUIParam &param);
	void appendLog(const std::string &line);
	void savePreferences() const;
	void loadPreferences();
	void saveCollapsedGroups() const;
	void loadCollapsedGroups();
	void importPresetFile(const std::string &path);
	void importControllerBindings(const std::string &path);
	void chooseControllerBindingsFile();
	void exportControllerBindingsFile();
	void queuePresetFile(const std::string &path);
	void choosePresetFile();
	void beginRemoteEdit(const std::string &group = {});
	void restoreValues(bool defaults);
	void applyPreset(const std::string &name);
	void applyGroupPreset(const std::string &name, const std::string &group);
	void applyClipboardValues(const std::string &values, bool highlightChanges = false);
	void selectNeighbor(const Neighbor &neighbor);
	void setAlwaysOnTop(bool enabled);
	void applyWindowOpacity();
	bool isLocalHost(const std::string &host) const;

	ofxRemoteUIClient client;
	ofxRemoteUIClient_ImGui gui;
	ControllerBindings controllers;

	std::string host = "127.0.0.1";
	std::string localHostAddress;
	int port = OFXREMOTEUI_PORT;
	int portBuffer = OFXREMOTEUI_PORT;
	std::string lastConnectedHost;
	int lastConnectedPort = OFXREMOTEUI_PORT;
	bool appHadFocus = false;
	char hostBuffer[256] = "127.0.0.1";
	char filterBuffer[256] = "";
	char bindingSearchBuffer[256] = "";
	char presetNameBuffer[128] = "";
	char groupPresetNameBuffer[128] = "";
	char clipboardBuffer[64 * 1024] = "";

	bool autoConnectToNewServers = false;
	bool onlyAutoConnectToLocalHost = true;
	bool continuousRefresh = false;
	bool highlightChangesSinceLoad = false;
	bool alwaysOnTop = false;
	bool showSettings = false;
	bool colorParamsUseHsv = false;
	bool showAbout = false;
	bool aboutIconLoaded = false;
	ofTexture aboutIcon;
	bool showStyleEditor = false;
	bool showImGuiDemo = false;
	bool showMetricsWindow = false;
	bool showBindings = false;
	bool focusBindings = false;
	bool bindingPopupRequested = false;
	bool bindingPopupActive = false;
	std::string bindingServerFilter;
	bool highlightPresetDiff = true;
	float windowColor[4] = {47.f/255.f, 47.f/255.f, 54.f/255.f, 1.0f};
	bool showLogPanel = false;
	bool showServerLogPanel = false;
	bool autoScrollLog = true;
	float scrollWheelGain = 1.f;
	bool receivedFullSync = false;
	std::size_t lastSyncCount = 0;
	float lastSyncTime = -1.0f;
	std::string selectedPreset;
	std::string status = "Disconnected";
	std::string lastPresetWarning;
	std::vector<std::string> logLines;
	std::vector<std::string> serverLogLines;
	std::vector<std::string> pendingPresetFiles;
	std::unordered_map<std::string, std::string> groupPresetSelection;
	std::unordered_map<std::string, std::unordered_set<std::string>> collapsedGroupsByServer;
	std::unordered_map<std::string, float> groupToggleTimes;
	std::unordered_map<std::string, float> groupContentHeights;
	std::unordered_map<std::string, RemoteUIParam> previousParams;
	std::unordered_map<std::string, RemoteUIParam> changeBaseline;
	std::unordered_set<std::string> changedSinceLoad;
	std::unordered_set<std::string> diffParams;
	std::unordered_set<std::string> missingPresetParams;
	float missingPresetWarningUntil = 0.f;
	std::unordered_set<std::string> blinkingBoundParams;
	float boundBlinkUntil = 0.0f;
	float changedHighlightPulse = 0.0f;
	float diffHighlightUntil = 0.0f;
	float continuousRefreshTimer = 0.0f;
	float monitorRefreshPoll = 1.f;
	int monitorFrameRate = 60;
	std::chrono::steady_clock::time_point frameDeadline{};
	std::chrono::steady_clock::time_point lastActivity{};
	int pacedFrameRate = 0;
	float lastLag = -1.0f;
	bool presetReplyPending = false;
	bool autoSavePreferences = true;
	float rowHeight = 20.7f;
	float columnBaseWidth = 300.0f;
	float windowOpacity = 1.f;
	std::string activeMouseSlider;
	float virtualSliderMouseX = 0.0f;
	bool relativeSliderTracking = false;

	float groupAnimationDuration = .18f;

};

#pragma once

#include "ofMain.h"
#include "ofxRemoteUIClient.h"
#include "ofxRemoteUIImGuiSearch.h"
#include "ofxRemoteUIClient_ImGui.h"
#include "ControllerBindings.h"
#include "FloatTimeline.h"

#include <array>
#include <deque>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <chrono>

struct ImVec2;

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
	ofRectangle drawParameterPanel();
	int minimumWindowWidth = 0;
	int appliedMinimumWidth = 0;
	struct Snapshot {
		std::vector<std::pair<std::string, RemoteUIParam>> params;
		std::unordered_map<std::string, size_t> byName;
		std::string clipboardText;
	};
	static constexpr int slotCount = 7;
	using Slots = std::array<Snapshot, slotCount>;
	std::unordered_map<std::string, Slots> slotsByServer;
	std::string slotServerIP;
	bool slotsDirty = false;
	bool slotStoreReadable = true;
	std::string slotServer() const;
	void loadSlots();
	void saveSlots();
	void drawSlots(float cellSize, float gap, size_t paramCount);
	std::array<bool, slotCount> recallableSlots();
	void captureSlot(int index);
	void useSlot(int index);
	bool canApplySlotValues();
	bool hasRemixPair() const;
	void assignRemixSlot(int slot, bool right);
	void drawRemixMixer(ImVec2 slotsTop, float cellSize, float gap, float width);
	void applyRemix();
	void updateRemix(bool released);
	void finishRemix();
	int remixLeft = -1, remixRight = -1;
	float remixPosition = 0.f;
	std::optional<float> pendingRemixPosition;
	double nextControllerRemixSend = 0;
	void drawMenuBar();
	void drawLogPanel();
	void drawServerLogPanel();
	void drawSettingsPanel();
	void drawAboutPanel();
	void drawBindingsPanel();
	void drawFloatTimeline();
	void drawParameterDetails(const std::string &name, const RemoteUIParam &parameter, bool canBind);
	const FloatTimeline *findFloatTimeline(const std::string &name) const;
	using TimelineClock = std::chrono::steady_clock;
	enum class TimelineTransport { Play, Pause, Restart };
	struct TimelineMenuState {
		bool canPlay = false, canPause = false, canRestart = false;
	};
	TimelineMenuState timelineMenuState();
	void controlAllTimelines(TimelineTransport command);
	void startTimeline(const std::string &name, double position, TimelineClock::time_point now = TimelineClock::now());
	void pauseTimeline(const std::string &name, const FloatTimeline &curve, TimelineClock::time_point now = TimelineClock::now());
	double timelinePosition(const std::string &name, const FloatTimeline &curve, TimelineClock::time_point now = TimelineClock::now()) const;
	void openFloatTimeline(const std::string &name);
	bool isTimelinePlaying(const std::string &name) const;
	void stopTimeline(const std::string &name);
	void updateFloatTimelines(std::chrono::steady_clock::time_point now);
	void loadFloatTimelines();
	void saveFloatTimelines();
	void importFloatTimeline(FloatTimeline &timeline);
	void exportFloatTimeline(const FloatTimeline &timeline);
	void timelineEdited();
	struct TimelinePlayback {
		TimelineClock::time_point start, nextSend;
	};
	std::unordered_map<std::string, std::unordered_map<std::string, FloatTimeline>> floatTimelines;
	std::unordered_map<std::string, TimelinePlayback> playingTimelines;
	std::unordered_map<std::string, double> timelinePositions;
	std::string timelineParameter;
	std::string timelineFileError;
	std::string timelineOperationError;
	bool timelineOpen = false;
	bool timelineFocus = false;
	bool timelinesDirty = false;
	bool timelineStoreReadable = true;
	TimelineClock::time_point timelineSaveAfter{};
	double timelinePreviewTime = 0;
	std::vector<std::size_t> timelineSelectedKeys;
	enum class TimelineDrag { None, Keys, SelectionBox, IncomingHandle, OutgoingHandle, Playhead };
	TimelineDrag timelineDrag = TimelineDrag::None;
	std::size_t timelineDragHandleKey = 0;
	glm::vec2 timelineDragOrigin{};
	std::vector<glm::dvec2> timelineDragKeyPositions;
	double timelineDragValueMin = 0, timelineDragValueMax = 1;
	void updateControllers(float dt);
	void applyControllerInput(const std::string &name, const ControllerBindings::Input &event);
	void blinkBoundParameters(bool midi);
	void toggleAllGroups();
	void captureChangeBaseline();
	void updateChangedParameter(const std::string &name);
	std::string bindingServer() const;
	void updateLocalHostAddress();
	void drawParameter(const std::string &name, const RemoteUIParam &p, const FloatTimeline *timeline);
	void drawGroupHeader(const std::string &name, const RemoteUIParam &param, std::unordered_set<std::string> &collapsedGroups);
	void connectTo(const std::string &host, int port);
	void disconnectFromServer();
	void clearConnectionView();
	struct Change {
		std::string name;
		RemoteUIParam before, after;
	};
	using Edit = std::vector<Change>;
	struct RemixDrag {
		std::vector<std::optional<Change>> changes;
		size_t skipped = 0;
		float sentPosition = -1.f;
		double nextSend = 0;
	};
	std::optional<RemixDrag> remixDrag;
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
	bool searchParameterDescriptions = true;
	ofxRemoteUIImGuiSearch parameterSearch;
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

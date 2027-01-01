#pragma once

#include "ofMain.h"
#include "ofxMidi.h"
#include <mutex>
#include <memory>
#include <map>
#include <vector>
#include <functional>
#include <optional>
#include <span>

#ifdef OFX_REMOTEUI_USE_SDL
#include "ofxSDLController.h"
#endif

// MIDI callbacks run on a backend thread; all binding and parameter work stays on the app thread.
class ControllerBindings : public ofxMidiListener {
public:
	struct Target {
		std::string name;
		bool remixFader = false;
		bool operator==(const Target &) const = default;
	};
	static Target remixTarget() { return {"Remix Fader", true}; }
	struct Binding {
		std::string server;
		Target target;
		std::string device, kind;
		int channel = 0, control = 0;
		bool invertRange = false;
	};
    struct Input { std::string device, kind; int channel = 0, control = 0; float value = 0; bool button = false; };
    std::vector<Binding> bindings;
	std::optional<Target> learning;
    bool toggleButtons = true;
    bool colorControlsAlpha = false;
    std::optional<bool> preferSdlJoystick;

    void setup();
    void shutdown();
    void selectJoystickBackend(bool useSdl);
    bool usingSdlJoystick() const { return sdlActive; }
    std::vector<std::string> connectedJoysticks() const;
    void newMidiMessage(ofxMidiMessage &m) override;
	void beginLearn(Target target);
    bool importFile(const std::string &path, std::string &error);
    static bool matchesFilters(const Binding &binding, const std::string &serverFilter, const std::string &paramFilter);
    bool exportFile(const std::string &path, const std::string &serverFilter, const std::string &paramFilter, size_t &exportedCount, std::string &error) const;
	void update(float dt, const std::string &server, std::function<void(const Target &, const Input &)> handler,
		std::function<bool(const Target &, const Input &)> canBind);
    void remove(size_t i);
    void removeAll();
    void setRangeInverted(size_t i, bool inverted);
    static std::string label(const Binding &b);
    bool wasRecentlyActivated(const Binding &binding) const;
private:
    std::vector<std::unique_ptr<ofxMidiIn>> inputs;
    std::vector<std::string> portNames;
    std::mutex mutex;
    std::vector<Input> pending;
    struct JoystickState {
        std::string device;
        std::vector<float> axes, axisBaseline;
        std::vector<unsigned char> buttons;
    };
    std::map<int, JoystickState> joysticks;
    bool sdlActive = false;
#ifdef OFX_REMOTEUI_USE_SDL
    ofxSDLController sdl;
#endif
    void pollJoysticks(std::vector<Input> &events);
    void readJoystick(int id, const std::string &device, std::span<const float> axes,
                      std::span<const unsigned char> buttons, std::vector<Input> &events);
    float refreshTimer = 0;
    Binding recentlyActivated;
    float activationHighlightTime = 0.f;
    void refreshMidi();
    void save() const;
    void load();
};

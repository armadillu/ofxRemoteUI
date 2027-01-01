#include "ControllerBindings.h"
#include "MidiFighterHighRes.h"
#include "ClientPaths.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <cctype>

void ControllerBindings::setup() {
    load();
    refreshMidi();
    const bool hasGlfwBindings = std::any_of(bindings.begin(), bindings.end(), [](const Binding &binding) {
        return binding.kind.starts_with("Joystick ") && !binding.device.starts_with("SDL: ");
    });
    selectJoystickBackend(preferSdlJoystick.value_or(!hasGlfwBindings));
}


void ControllerBindings::shutdown() {
    for (auto &p : inputs) { p->removeListener(this); p->closePort(); }
    inputs.clear();
#ifdef OFX_REMOTEUI_USE_SDL
    sdl.exit();
#endif
    sdlActive = false;
    joysticks.clear();
}

void ControllerBindings::selectJoystickBackend(bool useSdl) {
#ifdef OFX_REMOTEUI_USE_SDL
    if (useSdl && !sdlActive && !sdl.setup()) {
        ofLogWarning("ControllerBindings") << "SDL joystick input unavailable. Using GLFW.";
        useSdl = false;
    }
    if (!useSdl && sdlActive) sdl.exit();
    if (sdlActive != useSdl) joysticks.clear();
    sdlActive = useSdl;
#endif
    ofLogNotice("ControllerBindings") << "Joystick input: " << (sdlActive ? "SDL" : "GLFW");
}

std::vector<std::string> ControllerBindings::connectedJoysticks() const {
    std::vector<std::string> names;
    for (const auto &[id, state] : joysticks) {
        const auto start = sdlActive ? 5 : 0;
        names.push_back(state.device.substr(start, state.device.rfind(" [") - start));
    }
    return names;
}


void ControllerBindings::newMidiMessage(ofxMidiMessage &m) {
        Input e; e.device = m.portName; e.channel = m.channel;
        if (m.status == MIDI_SYSEX) {
            MidiFighterHighRes::Message highRes;
            if (!MidiFighterHighRes::decode(m.bytes, highRes)) return;
            e.kind = "MIDI CC"; e.channel = highRes.channel; e.control = highRes.control; e.value = highRes.value;
        }
        else if (m.status == MIDI_CONTROL_CHANGE) { e.kind = "MIDI CC"; e.control = m.control; e.value = m.value / 127.f; }
        else if (m.status == MIDI_NOTE_ON || m.status == MIDI_NOTE_OFF) {
            e.kind = "MIDI Note"; e.control = m.pitch; e.button = true;
            e.value = m.status == MIDI_NOTE_ON && m.velocity > 0 ? 1.f : 0.f;
        } else return;
        std::lock_guard<std::mutex> lock(mutex);
        if (pending.size() < 1024) pending.push_back(std::move(e));
    }


void ControllerBindings::beginLearn(Target target) {
	learning = std::move(target);
    for (auto &[id, state] : joysticks) state.axisBaseline.clear();
}

void ControllerBindings::readJoystick(int id, const std::string &device, std::span<const float> axes,
                                      std::span<const unsigned char> buttons, std::vector<Input> &events) {
    auto &state = joysticks[id];
    if (state.device != device) {
        state = JoystickState{};
        state.device = device;
        ofLogNotice("ControllerBindings") << "Joystick connected: " << device << " (" << axes.size()
            << " axes, " << buttons.size() << " buttons)";
    }
    if (state.axes.size() != axes.size()) state.axes.assign(axes.begin(), axes.end());
    if (state.buttons.size() != buttons.size()) state.buttons.assign(buttons.begin(), buttons.end());
	const bool isLearning = learning.has_value();
    if (isLearning && state.axisBaseline.size() != axes.size()) {
        state.axisBaseline.assign(axes.begin(), axes.end());
    }
    const auto &referenceAxes = isLearning ? state.axisBaseline : state.axes;
    const float threshold = isLearning ? .75f : .01f;
    for (int i = 0; i < static_cast<int>(axes.size()); ++i) {
        if (std::abs(axes[i] - referenceAxes[i]) > threshold) {
            events.push_back({device, "Joystick Axis", 0, i, ofClamp((axes[i] + 1.f) * .5f, 0.f, 1.f), false});
            state.axes[i] = axes[i];
        }
    }
    for (int i = 0; i < static_cast<int>(buttons.size()); ++i) {
        if (buttons[i] != state.buttons[i]) {
            events.push_back({device, "Joystick Button", 0, i, buttons[i] ? 1.f : 0.f, true});
            state.buttons[i] = buttons[i];
        }
    }
}

void ControllerBindings::pollJoysticks(std::vector<Input> &events) {
    std::vector<int> connected;
#ifdef OFX_REMOTEUI_USE_SDL
    if (sdlActive) {
        sdl.update();
        std::vector<float> axes;
        std::vector<unsigned char> buttons;
        const Uint8 hatDirections[] = {SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT};
        for (int index = 0; index < sdl.size(); ++index) {
            const auto id = sdl.instanceID(index);
            connected.push_back(id);
            char guid[33]{};
            SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(SDL_JoystickFromInstanceID(id)), guid, sizeof(guid));
            const auto name = sdl.name(index);
            const std::string device = "SDL: " + (name.empty() ? std::string("Joystick") : name) + " [" + guid + "]";
            axes.resize(std::max(0, sdl.numRawAxes(index)));
            const int rawButtons = std::max(0, sdl.numRawButtons(index));
            const int hats = std::max(0, sdl.numRawHats(index));
            buttons.resize(rawButtons + hats * 4);
            for (int i = 0; i < static_cast<int>(axes.size()); ++i) axes[i] = sdl.rawAxis(index, i);
            for (int i = 0; i < rawButtons; ++i) buttons[i] = sdl.rawButton(index, i);
            for (int hat = 0; hat < hats; ++hat) {
                for (int direction = 0; direction < 4; ++direction) {
                    buttons[rawButtons + hat * 4 + direction] = (sdl.rawHat(index, hat) & hatDirections[direction]) != 0;
                }
            }
            readJoystick(id, device, axes, buttons, events);
        }
    } else
#endif
    {
        for (int id = GLFW_JOYSTICK_1; id <= GLFW_JOYSTICK_LAST; ++id) {
            if (!glfwJoystickPresent(id)) continue;
            connected.push_back(id);
            const char *name = glfwGetJoystickName(id), *guid = glfwGetJoystickGUID(id);
            const std::string device = std::string(name ? name : "Joystick") + " [" + (guid ? guid : "unknown") + "]";
            int axisCount = 0, buttonCount = 0;
            const float *axes = glfwGetJoystickAxes(id, &axisCount);
            const unsigned char *buttons = glfwGetJoystickButtons(id, &buttonCount);
            readJoystick(id, device, axes ? std::span(axes, axisCount) : std::span<const float>{},
                         buttons ? std::span(buttons, buttonCount) : std::span<const unsigned char>{}, events);
        }
    }
    std::erase_if(joysticks, [&connected](const auto &entry) {
        if (std::find(connected.begin(), connected.end(), entry.first) != connected.end()) return false;
        ofLogNotice("ControllerBindings") << "Joystick disconnected: " << entry.second.device;
        return true;
    });
}


static ControllerBindings::Target bindingTarget(const ofJson &item) {
	if (item.value("remixFader", false)) return ControllerBindings::remixTarget();
	return {item.at("param").get<std::string>()};
}

static ofJson bindingJson(const ControllerBindings::Binding &binding) {
	ofJson item = {{"server", binding.server}, {"param", binding.target.name}, {"device", binding.device},
		{"kind", binding.kind}, {"channel", binding.channel}, {"control", binding.control}, {"invertRange", binding.invertRange}};
	// A server can also have a real parameter named "Remix Fader".
	if (binding.target.remixFader) item["remixFader"] = true;
	return item;
}

bool ControllerBindings::importFile(const std::string &path, std::string &error) {
        std::vector<Binding> imported;
        try {
            const auto json = ofLoadJson(path);
            if (!json.is_array()) { error = "Bindings file must contain a JSON array"; return false; }
            for (const auto &item : json) {
                Binding binding;
                binding.server = item.value("server", std::string());
				binding.target = bindingTarget(item);
                binding.device = item.at("device").get<std::string>();
                binding.kind = item.at("kind").get<std::string>();
                binding.channel = item.value("channel", 0);
                binding.control = item.at("control").get<int>();
                binding.invertRange = item.value("invertRange", false);
				if (binding.target.name.empty() || binding.device.empty() || binding.kind.empty()) throw std::runtime_error("Binding is missing required fields");
                imported.push_back(std::move(binding));
            }
        } catch (const std::exception &e) {
            error = std::string("Could not parse bindings JSON: ") + e.what();
            return false;
        }
        bindings = std::move(imported);
        save();
        return true;
    }


bool ControllerBindings::matchesFilters(const Binding &binding, const std::string &serverFilter, const std::string &paramFilter) {
        if (!serverFilter.empty() && binding.server != serverFilter) return false;
        if (paramFilter.empty()) return true;
		std::string name = binding.target.name;
        std::string filter = paramFilter;
        const auto lowercase = [](std::string &value) {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        };
        lowercase(name);
        lowercase(filter);
        return name.find(filter) != std::string::npos;
    }


bool ControllerBindings::exportFile(const std::string &path, const std::string &serverFilter, const std::string &paramFilter, size_t &exportedCount, std::string &error) const {
        ofJson json = ofJson::array();
        for (const auto &binding : bindings) {
            if (!matchesFilters(binding, serverFilter, paramFilter)) continue;
			json.push_back(bindingJson(binding));
        }
        exportedCount = json.size();
        std::ofstream output(path, std::ios::binary);
        if (!output) { error = "Could not create bindings file"; return false; }
        output << json.dump(2) << '\n';
        if (!output) { error = "Could not write bindings file"; return false; }
        return true;
    }


void ControllerBindings::update(float dt, const std::string &server, std::function<void(const Target &, const Input &)> handler,
	std::function<bool(const Target &, const Input &)> canBind) {
        refreshTimer += dt;
        activationHighlightTime = std::max(0.f, activationHighlightTime - dt);
        if (refreshTimer >= 3.f) { refreshTimer = 0; refreshMidi(); }
        std::vector<Input> events;
        { std::lock_guard<std::mutex> lock(mutex); events.swap(pending); }
        pollJoysticks(events);
        for (const auto &event : events) {
			if (learning) {
                if (event.button && event.value == 0) continue;
				if (!canBind(*learning, event)) continue;
                auto match = [&](const Binding &b) { return b.server == server && b.device == event.device && b.kind == event.kind && b.channel == event.channel && b.control == event.control; };
                bindings.erase(std::remove_if(bindings.begin(), bindings.end(), match), bindings.end());
				bindings.push_back({server, *learning, event.device, event.kind, event.channel, event.control});
				learning.reset(); save(); continue;
            }
            for (const auto &b : bindings) if (b.server == server && b.device == event.device && b.kind == event.kind && b.channel == event.channel && b.control == event.control) {
                recentlyActivated = b;
                activationHighlightTime = .45f;
                Input mappedEvent = event;
                if (!event.button && b.invertRange) mappedEvent.value = 1.f - mappedEvent.value;
				handler(b.target, mappedEvent);
            }
        }
    }


void ControllerBindings::remove(size_t i) { if (i < bindings.size()) { bindings.erase(bindings.begin() + i); save(); } }

void ControllerBindings::removeAll() {
    if (bindings.empty()) return;
    bindings.clear();
    save();
}

void ControllerBindings::setRangeInverted(size_t i, bool inverted) {
    if (i >= bindings.size() || bindings[i].invertRange == inverted) return;
    bindings[i].invertRange = inverted;
    save();
}


std::string ControllerBindings::label(const Binding &b) { return b.device + " — " + b.kind + " " + ofToString(b.control) + (b.channel ? " / ch " + ofToString(b.channel) : ""); }


void ControllerBindings::refreshMidi() {
        try {
            ofxMidiIn probe; auto names = probe.getInPortList();
            if (names == portNames) return;
            for (auto &p : inputs) { p->removeListener(this); p->closePort(); }
            inputs.clear(); portNames = names;
            for (unsigned i = 0; i < names.size(); ++i) {
                auto p = std::make_unique<ofxMidiIn>();
                p->ignoreTypes(false, true, true); // High-resolution Twister messages arrive as SysEx.
                if (p->openPort(i)) { p->addListener(this); inputs.push_back(std::move(p)); }
            }
        } catch (const std::exception &e) { ofLogWarning("ControllerBindings") << e.what(); }
    }


void ControllerBindings::save() const {
        ofJson json = ofJson::array();
		for (const auto &b : bindings) json.push_back(bindingJson(b));
        ofSavePrettyJson(ClientPaths::settingsFile("controller-bindings.json"), json);
    }


void ControllerBindings::load() {
        const auto path = ClientPaths::existingSettingsFile("controller-bindings.json");
        if (!ofFile::doesFileExist(path)) return;
        try {
            auto json = ofLoadJson(path);
			for (const auto &j : json) bindings.push_back({j.at("server").get<std::string>(), bindingTarget(j),
				j.at("device").get<std::string>(), j.at("kind").get<std::string>(), j.at("channel").get<int>(),
				j.at("control").get<int>(), j.value("invertRange", false)});
        } catch (const std::exception &e) { ofLogWarning("ControllerBindings") << "Could not load bindings: " << e.what(); }
    }



bool ControllerBindings::wasRecentlyActivated(const Binding &binding) const {
    return activationHighlightTime > 0.f
        && recentlyActivated.server == binding.server
		&& recentlyActivated.target == binding.target
        && recentlyActivated.device == binding.device
        && recentlyActivated.kind == binding.kind
        && recentlyActivated.channel == binding.channel
        && recentlyActivated.control == binding.control;
}

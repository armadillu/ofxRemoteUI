#include "ControllerBindings.h"
#include "MidiFighterHighRes.h"
#include "ClientPaths.h"
#include "ClientJson.h"
#include <SDL2/SDL.h>
#include <iostream>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <cctype>

void ControllerBindings::setup() {
	load();
	refreshMidi();
	SDL_SetMainReady();
	SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	sdlActive = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
	if (!sdlActive) {
		std::cerr << "SDL joystick initialization failed: " << SDL_GetError() << '\n';
		return;
	}
	SDL_JoystickEventState(SDL_IGNORE);
	SDL_GameControllerEventState(SDL_IGNORE);
}

void ControllerBindings::shutdown() {
	inputs.clear();
	for (auto &[id, device] : devices) SDL_JoystickClose(device);
	devices.clear();
	joysticks.clear();
	if (sdlActive) SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
	sdlActive = false;
}

std::vector<std::string> ControllerBindings::connectedJoysticks() const {
	std::vector<std::string> names;
	for (const auto &[id, state] : joysticks) {
		names.push_back(state.device.substr(5, state.device.rfind(" [") - 5));
	}
	return names;
}

void ControllerBindings::pollMidi(std::vector<Input> &events) {
	std::vector<unsigned char> bytes;
	for (const auto &port : inputs) {
		// Limit work per device so a continuous MIDI stream cannot starve the UI.
		for (int i = 0; i < 1024; ++i) {
			port.input->getMessage(&bytes);
			if (bytes.empty()) break;
			if (bytes[0] == 0xf0) {
				MidiFighterHighRes::Message m;
				if (MidiFighterHighRes::decode(bytes, m))
					events.push_back({port.name, "MIDI CC", m.channel, m.control, m.value, false});
				continue;
			}
			if (bytes.size() != 3) continue;
			const int channel = (bytes[0] & 15) + 1;
			const int status = bytes[0] & 0xf0;
			if (status == 0xb0) {
				events.push_back({port.name, "MIDI CC", channel, bytes[1], bytes[2] / 127.f, false});
			} else if (status == 0x90 || status == 0x80) {
				const bool pressed = status == 0x90 && bytes[2] != 0;
				events.push_back({port.name, "MIDI Note", channel, bytes[1], pressed ? 1.f : 0.f, true});
			}
		}
	}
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
		std::clog << "Joystick connected: " << device << " (" << axes.size()
			<< " axes, " << buttons.size() << " buttons)" << std::endl;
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
			events.push_back({device, "Joystick Axis", 0, i, std::clamp((axes[i] + 1.f) * .5f, 0.f, 1.f), false});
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
	if (!sdlActive) return;
	SDL_PumpEvents();
	SDL_JoystickUpdate();
	std::erase_if(devices, [&](const auto &entry) {
		if (SDL_JoystickGetAttached(entry.second)) return false;
		std::clog << "Joystick disconnected: " << joysticks.at(entry.first).device << '\n';
		joysticks.erase(entry.first);
		SDL_JoystickClose(entry.second);
		return true;
	});
	const int count = SDL_NumJoysticks();
	for (int index = 0; index < count; ++index) {
		const auto id = SDL_JoystickGetDeviceInstanceID(index);
		if (id < 0 || devices.contains(id)) continue;
		auto *stick = SDL_JoystickOpen(index);
		if (!stick) continue;
		devices.emplace(id, stick);
	}
	for (auto [id, stick] : devices) {
		char guid[33]{};
		SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(stick), guid, sizeof(guid));
		const char *name = SDL_JoystickName(stick);
		const std::string device = std::string("SDL: ") + (name ? name : "Joystick") + " [" + guid + "]";
		std::vector<float> axes(std::max(0, SDL_JoystickNumAxes(stick)));
		for (int axis = 0; axis < int(axes.size()); ++axis) {
			const auto raw = SDL_JoystickGetAxis(stick, axis);
			axes[axis] = raw / (raw < 0 ? 32768.f : 32767.f);
		}
		std::vector<unsigned char> buttons;
		for (int i = 0; i < SDL_JoystickNumButtons(stick); ++i) buttons.push_back(SDL_JoystickGetButton(stick, i));
		for (int i = 0; i < SDL_JoystickNumHats(stick); ++i) {
			const auto hat = SDL_JoystickGetHat(stick, i);
			for (auto direction : {SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT})
				buttons.push_back((hat & direction) != 0);
		}
		readJoystick(id, device, axes, buttons, events);
	}
}

static ControllerBindings::Target bindingTarget(const Json &item) {
	if (item.value("remixFader", false)) return ControllerBindings::remixTarget();
	return {item.at("param").get<std::string>()};
}

static Json bindingJson(const ControllerBindings::Binding &binding) {
	Json item = {{"server", binding.server}, {"param", binding.target.name}, {"device", binding.device},
		{"kind", binding.kind}, {"channel", binding.channel}, {"control", binding.control}, {"invertRange", binding.invertRange}};
	// A server can also have a real parameter named "Remix Fader".
	if (binding.target.remixFader) item["remixFader"] = true;
	return item;
}

bool ControllerBindings::importFile(const std::string &path, std::string &error) {
	std::vector<Binding> imported;
	try {
		const auto json = readJson(path);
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
	Json json = Json::array();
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
	pollMidi(events);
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

std::string ControllerBindings::label(const Binding &b) { return b.device + " — " + b.kind + " " + std::to_string(b.control) + (b.channel ? " / ch " + std::to_string(b.channel) : ""); }

void ControllerBindings::refreshMidi() {
#ifdef __linux__
	// RtMidi prints its own error on every attempt to open an absent sequencer.
	std::error_code error;
	if (!std::filesystem::exists("/dev/snd/seq", error)) {
		if (!midiUnavailable) std::cerr << "MIDI unavailable: no ALSA sequencer at /dev/snd/seq\n";
		midiUnavailable = true;
		inputs.clear();
		portNames.clear();
		return;
	}
#endif
	try {
		RtMidiIn probe;
		std::vector<std::string> names;
		for (unsigned i = 0; i < probe.getPortCount(); ++i) names.push_back(probe.getPortName(i));
		if (midiUnavailable) std::clog << "MIDI input available again\n";
		midiUnavailable = false;
		if (names == portNames) return;
		inputs.clear();
		portNames.clear();
		for (unsigned i = 0; i < names.size(); ++i) {
			auto input = std::make_unique<RtMidiIn>(RtMidi::UNSPECIFIED, "RemoteUI", 1024);
			input->ignoreTypes(false, true, true);
			input->openPort(i);
			inputs.push_back({names[i], std::move(input)});
		}
		portNames = std::move(names);
		std::clog << "Open MIDI inputs: " << inputs.size() << '\n';
	} catch (const std::exception &error) {
		if (!midiUnavailable) std::cerr << "MIDI input unavailable: " << error.what() << '\n';
		midiUnavailable = true;
	}
}

void ControllerBindings::save() const {
	Json json = Json::array();
	for (const auto &b : bindings) json.push_back(bindingJson(b));
	if (!saveJson(ClientPaths::settingsFile("controller-bindings.json"), json))
		std::cerr << "Cannot save controller bindings\n";
}

void ControllerBindings::load() {
	const auto path = ClientPaths::existingSettingsFile("controller-bindings.json");
	if (!std::filesystem::exists(path)) return;
	try {
		auto json = readJson(path);
		for (const auto &j : json) bindings.push_back({j.at("server").get<std::string>(), bindingTarget(j),
			j.at("device").get<std::string>(), j.at("kind").get<std::string>(), j.at("channel").get<int>(),
			j.at("control").get<int>(), j.value("invertRange", false)});
	} catch (const std::exception &e) { std::cerr << "Could not load bindings: " << e.what() << std::endl; }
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

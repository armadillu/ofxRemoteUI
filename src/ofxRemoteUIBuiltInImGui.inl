#include "imgui_internal.h"
#include <sstream>

namespace {

constexpr char builtInImGuiSettingsType[] = "ofxRemoteUI";
constexpr char builtInImGuiSettingsEntry[] = "BuiltInClient";

void readBuiltInImGuiScale(float &value, const char *line) {
	float scale;
	if (std::sscanf(line, "Scale=%f", &scale) == 1 && std::isfinite(scale)) {
		value = ofClamp(scale, .7f, 1.7f);
	}
}

float &builtInImGuiScaleSetting() {
	if (auto *handler = ImGui::FindSettingsHandler(builtInImGuiSettingsType)) {
		return *static_cast<float *>(handler->UserData);
	}

	auto *context = ImGui::GetCurrentContext();
	auto *scale = new float(1.f);
	// The host may already have loaded its settings before setting up RemoteUI.
	// Read just our entry from ImGui's retained copy to leave its layout alone.
	if (!context->SettingsIniData.empty()) {
		std::istringstream settings(context->SettingsIniData.c_str());
		const std::string header = std::string("[") + builtInImGuiSettingsType + "][" + builtInImGuiSettingsEntry + "]";
		bool inEntry = false;
		for (std::string line; std::getline(settings, line);) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (!line.empty() && line.front() == '[') inEntry = line == header;
			else if (inEntry) readBuiltInImGuiScale(*scale, line.c_str());
		}
	}

	ImGuiSettingsHandler handler;
	handler.TypeName = builtInImGuiSettingsType;
	handler.TypeHash = ImHashStr(handler.TypeName);
	handler.UserData = scale;
	handler.ReadOpenFn = [](ImGuiContext *, ImGuiSettingsHandler *handler, const char *name) -> void * {
		return std::strcmp(name, builtInImGuiSettingsEntry) == 0 ? handler->UserData : nullptr;
	};
	handler.ReadLineFn = [](ImGuiContext *, ImGuiSettingsHandler *, void *entry, const char *line) {
		readBuiltInImGuiScale(*static_cast<float *>(entry), line);
	};
	handler.WriteAllFn = [](ImGuiContext *, ImGuiSettingsHandler *handler, ImGuiTextBuffer *out) {
		out->appendf("[%s][%s]\nScale=%.3f\n\n", handler->TypeName, builtInImGuiSettingsEntry,
			*static_cast<float *>(handler->UserData));
	};
	ImGui::AddSettingsHandler(&handler);

	// Leave this handler in the host context after the panel detaches so ImGui
	// can still write the scale when it saves its settings at shutdown.
	ImGuiContextHook cleanup;
	cleanup.Type = ImGuiContextHookType_Shutdown;
	cleanup.UserData = scale;
	cleanup.Callback = [](ImGuiContext *, ImGuiContextHook *hook) {
		delete static_cast<float *>(hook->UserData);
	};
	ImGui::AddContextHook(context, &cleanup);
	return *scale;
}

void adjustBuiltInImGuiScale(float delta) {
	auto &scale = builtInImGuiScaleSetting();
	const float updated = ofClamp(scale + delta, .7f, 1.7f);
	if (updated == scale) return;
	scale = updated;
	ImGui::MarkIniSettingsDirty();
}


struct BuiltInImGuiGroup {
	std::string name;
	const RemoteUIParam *header = nullptr;
	std::vector<const std::string *> params;

	bool isNamed() const {
		return !name.empty() && name != OFXREMOTEUI_DEFAULT_PARAM_GROUP;
	}
	size_t layoutRows() const {
		return params.size() + (isNamed() ? 2 : 1); // Include the header and spacing.
	}
};

ImFont *loadBuiltInImGuiGroupFont() {
	const auto path = ofToDataPath("fonts/Rubik-Bold.ttf", true);
	auto *fonts = ImGui::GetIO().Fonts;
	if (fonts->Locked || !ofFile::doesFileExist(path, false)) return nullptr;
	if (fonts->Fonts.empty()) fonts->AddFontDefaultVector();
	return fonts->AddFontFromFileTTF(path.c_str(), 17.f);
}

const char *builtInImGuiParamType(RemoteUIParamType type) {
	switch (type) {
		case REMOTEUI_PARAM_FLOAT: return "Float";
		case REMOTEUI_PARAM_INT: return "Int";
		case REMOTEUI_PARAM_BOOL: return "Bool";
		case REMOTEUI_PARAM_STRING: return "String";
		case REMOTEUI_PARAM_ENUM: return "Enum";
		case REMOTEUI_PARAM_COLOR: return "Color";
		default: return "Unknown";
	}
}

void drawBuiltInImGuiParamTooltip(const std::string &name, const RemoteUIParam &p) {
	if (!ImGui::BeginTooltip()) return;
	ImGui::Text("Param: \"%s\"", name.c_str());
	ImGui::Text("Type: %s", builtInImGuiParamType(p.type));
	if (p.type == REMOTEUI_PARAM_FLOAT && p.minFloat < p.maxFloat) {
		ImGui::Text("Range: [%.6g .. %.6g]", p.minFloat, p.maxFloat);
	} else if ((p.type == REMOTEUI_PARAM_INT || p.type == REMOTEUI_PARAM_ENUM) && p.minInt < p.maxInt) {
		ImGui::Text("Range: [%d .. %d]", p.minInt, p.maxInt);
	} else if (p.type == REMOTEUI_PARAM_COLOR) {
		ImGui::Text("RGBA hex: #%02X%02X%02X%02X", unsigned(p.redVal), unsigned(p.greenVal), unsigned(p.blueVal), unsigned(p.alphaVal));
	}
	if (!p.description.empty()) {
		ImGui::Separator();
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36.f);
		ImGui::Text("Description: %s", p.description.c_str());
		ImGui::PopTextWrapPos();
	}
	ImGui::EndTooltip();
}

bool drawBuiltInImGuiGroupTitle(const std::string &title, ImFont *boldFont, bool filtering) {
	const std::string label = boldFont ? title + "###group-title" : "###group-title";
	if (boldFont) ImGui::PushFont(boldFont, 0.f);
	const bool expanded = filtering
		? ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_Leaf |
			ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Bullet)
		: ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
	if (boldFont) {
		ImGui::PopFont();
	} else if (ImGui::IsItemVisible()) {
		// Use the current face with a slight overdraw if the app has no Rubik Bold asset.
		const auto min = ImGui::GetItemRectMin();
		const auto max = ImGui::GetItemRectMax();
		const auto padding = ImGui::GetStyle().FramePadding;
		const float size = ImGui::GetFontSize();
		const ImVec2 text(min.x + size + 3.f * padding.x, min.y + (max.y - min.y - size) * .5f);
		auto *draw = ImGui::GetWindowDrawList();
		const auto color = ImGui::GetColorU32(ImGuiCol_Text);
		draw->PushClipRect(min, max, true);
		draw->AddText(text, color, title.c_str());
		draw->AddText({text.x + std::max(.5f, size * .045f), text.y}, color, title.c_str());
		draw->PopClipRect();
	}
	return expanded;
}

bool editBuiltInImGuiBool(RemoteUIParam &p, float controlWidth) {
	const auto pos = ImGui::GetCursorScreenPos();
	const auto &style = ImGui::GetStyle();
	const float frameHeight = ImGui::GetFrameHeight();
	ImGui::GetWindowDrawList()->AddRectFilled(pos, {pos.x + controlWidth, pos.y + frameHeight},
		ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);

	const float buttonWidth = std::min(controlWidth, std::max(2.f * frameHeight,
		ImGui::CalcTextSize("OFF").x + 2.f * style.FramePadding.x));
	const float buttonHeight = std::max(1.f, frameHeight - 4.f);
	ImGui::Dummy({0.f, frameHeight});
	ImGui::SameLine(0.f, 0.f);
	ImGui::SetCursorScreenPos({pos.x + (controlWidth - buttonWidth) * .5f,
		pos.y + (frameHeight - buttonHeight) * .5f});

	const float r = p.a ? p.r / 255.f : .5f;
	const float g = p.a ? p.g / 255.f : .5f;
	const float b = p.a ? p.b / 255.f : .5f;
	const float tint = p.boolVal ? .45f : .10f;
	const float base = p.boolVal ? .16f : .18f;
	const auto color = [&](float lift) {
		return ImVec4(base + lift + tint * r, base + lift + tint * g, base + lift + tint * b, 1.f);
	};
	ImGui::PushStyleColor(ImGuiCol_Button, color(0.f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(.08f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, color(.14f));
	ImGui::PushStyleColor(ImGuiCol_Text, {1.f, 1.f, 1.f, 1.f});
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {style.FramePadding.x, 0.f});
	const bool changed = ImGui::Button(p.boolVal ? "ON###value" : "OFF###value", {buttonWidth, buttonHeight});
	ImGui::PopStyleVar(2);
	ImGui::PopStyleColor(4);
	if (changed) p.boolVal = !p.boolVal;
	return changed;
}

bool editBuiltInImGuiParam(RemoteUIParam &p, float controlWidth) {
	switch (p.type) {
		case REMOTEUI_PARAM_FLOAT:
			if (p.minFloat < p.maxFloat && p.minFloat > -FLT_MAX / 2 && p.maxFloat < FLT_MAX / 2) {
				return ImGui::SliderFloat("##value", &p.floatVal, p.minFloat, p.maxFloat, "%.4g", ImGuiSliderFlags_AlwaysClamp);
			}
			if (!ImGui::InputFloat("##value", &p.floatVal, 0.f, 0.f, "%.4g")) return false;
			if (p.minFloat < p.maxFloat) p.floatVal = ofClamp(p.floatVal, p.minFloat, p.maxFloat);
			return true;
		case REMOTEUI_PARAM_INT:
			if (p.minInt < p.maxInt && p.minInt > INT_MIN / 2 && p.maxInt < INT_MAX / 2) {
				return ImGui::SliderInt("##value", &p.intVal, p.minInt, p.maxInt, "%d", ImGuiSliderFlags_AlwaysClamp);
			}
			if (!ImGui::InputInt("##value", &p.intVal, 0)) return false;
			if (p.minInt < p.maxInt) p.intVal = ofClamp(p.intVal, p.minInt, p.maxInt);
			return true;
		case REMOTEUI_PARAM_BOOL:
			return editBuiltInImGuiBool(p, controlWidth);
		case REMOTEUI_PARAM_ENUM: {
			const auto index = static_cast<long long>(p.intVal) - p.minInt;
			const char *preview = index >= 0 && index < static_cast<long long>(p.enumList.size())
				? p.enumList[index].c_str() : "(invalid)";
			bool changed = false;
			if (ImGui::BeginCombo("##value", preview)) {
				for (int i = 0; i < static_cast<int>(p.enumList.size()) && p.minInt + static_cast<long long>(i) <= p.maxInt; ++i) {
					ImGui::PushID(i);
					if (ImGui::Selectable(p.enumList[i].c_str(), i == index)) {
						p.intVal = p.minInt + i;
						changed = true;
					}
					if (i == index) ImGui::SetItemDefaultFocus();
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			return changed;
		}
		case REMOTEUI_PARAM_STRING: {
			std::vector<char> value(p.stringVal.begin(), p.stringVal.end());
			value.resize(value.size() + 32);
			auto resize = [](ImGuiInputTextCallbackData *data) {
				auto &buffer = *static_cast<std::vector<char> *>(data->UserData);
				buffer.resize(data->BufSize);
				data->Buf = buffer.data();
				return 0;
			};
			if (!ImGui::InputText("##value", value.data(), value.size(), ImGuiInputTextFlags_CallbackResize, resize, &value)) return false;
			p.stringVal = value.data();
			return true;
		}
		case REMOTEUI_PARAM_COLOR: {
			float rgba[] = {p.redVal / 255.f, p.greenVal / 255.f, p.blueVal / 255.f, p.alphaVal / 255.f};
			if (!ImGui::ColorEdit4("##value", rgba, ImGuiColorEditFlags_AlphaBar)) return false;
			p.redVal = static_cast<unsigned char>(ofClamp(rgba[0], 0.f, 1.f) * 255.f + .5f);
			p.greenVal = static_cast<unsigned char>(ofClamp(rgba[1], 0.f, 1.f) * 255.f + .5f);
			p.blueVal = static_cast<unsigned char>(ofClamp(rgba[2], 0.f, 1.f) * 255.f + .5f);
			p.alphaVal = static_cast<unsigned char>(ofClamp(rgba[3], 0.f, 1.f) * 255.f + .5f);
			return true;
		}
		default:
			return false;
	}
}

bool drawBuiltInImGuiParam(const std::string &name, RemoteUIParam &p) {
	ImGui::PushID(name.c_str());
	const auto pos = ImGui::GetCursorScreenPos();
	const float width = ImGui::GetContentRegionAvail().x;
	const float gap = ImGui::GetStyle().ItemSpacing.x;
	const float controlWidth = std::max(1.f, (width - gap) * .5f);
	if (p.a) {
		ImGui::GetWindowDrawList()->AddRectFilled(pos, {pos.x + width, pos.y + ImGui::GetFrameHeight()},
			ImGui::GetColorU32(ImVec4(p.r / 255.f, p.g / 255.f, p.b / 255.f, p.a / 255.f)), ImGui::GetStyle().FrameRounding);
	}
	const float frame = ImGui::GetStyleColorVec4(ImGuiCol_Text).x < .5f ? 1.f : .08f;
	ImGui::PushStyleColor(ImGuiCol_FrameBg, {frame, frame, frame, .25f});
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, {frame, frame, frame, .38f});
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, {frame, frame, frame, .48f});
	const bool tinted = p.a && (p.type == REMOTEUI_PARAM_FLOAT || p.type == REMOTEUI_PARAM_INT);
	if (tinted) {
		const float r = p.r / 255.f, g = p.g / 255.f, b = p.b / 255.f;
		ImGui::PushStyleColor(ImGuiCol_SliderGrab, {.22f + .48f * r, .22f + .48f * g, .22f + .48f * b, 1.f});
		ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, {.35f + .42f * r, .35f + .42f * g, .35f + .42f * b, 1.f});
	}
	ImGui::SetNextItemWidth(controlWidth);
	const bool changed = editBuiltInImGuiParam(p, controlWidth);
	ImGui::PopStyleColor(tinted ? 5 : 3);

	ImGui::SameLine();
	const ImVec2 labelPos(pos.x + controlWidth + gap, pos.y);
	const float rowHeight = ImGui::GetFrameHeight();
	ImGui::SetCursorScreenPos(labelPos);
	ImGui::Dummy({controlWidth, rowHeight});
	auto *draw = ImGui::GetWindowDrawList();
	draw->PushClipRect(labelPos, {pos.x + width, pos.y + rowHeight}, true);
	draw->AddText({labelPos.x, pos.y + ImGui::GetStyle().FramePadding.y}, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
	draw->PopClipRect();
	if (ImGui::IsItemHovered()) drawBuiltInImGuiParamTooltip(name, p);
	ImGui::PopID();
	return changed;
}

} // namespace

void ofxRemoteUIServer::detachBuiltInImGui() {
	if (!hostImGuiContext) return;
	ImGui::RemoveContextHook(hostImGuiContext, hostImGuiFrameHook);
	ImGui::RemoveContextHook(hostImGuiContext, hostImGuiShutdownHook);
	hostImGuiContext = nullptr;
	builtInImGuiGroupFont = nullptr;
}

void ofxRemoteUIServer::finishBuiltInImGui() {
	detachBuiltInImGui();
	builtInImGui.shutdown();
	builtInImGuiContext = nullptr;
	builtInImGuiGroupFont = nullptr;
}

void ofxRemoteUIServer::drawBuiltInImGui() {
	auto *context = ImGui::GetCurrentContext();
	if (context && context != builtInImGuiContext) {
		auto &io = ImGui::GetIO();
		const auto viewportBackends = ImGuiBackendFlags_PlatformHasViewports | ImGuiBackendFlags_RendererHasViewports;
		if (!(io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) &&
			(io.BackendFlags & viewportBackends) == viewportBackends && context->FrameCount != 1) {
			// The host may have already rendered this frame with viewports disabled.
			if (!context->WithinFrameScope && context->FrameCount > 0 && context->FrameCountPlatformEnded < context->FrameCount) {
				ImGui::UpdatePlatformWindows();
			}
			io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
		}
		if (hostImGuiContext == context) return;

		// The app's draw callback normally finishes its frame before RemoteUI's draw callback.
		// Add the window before the host ends subsequent frames, using its input and renderer.
		detachBuiltInImGui();
		hostImGuiContext = context;
		builtInImGuiGroupFont = loadBuiltInImGuiGroupFont();

		ImGuiContextHook hook;
		hook.UserData = this;
		hook.Type = ImGuiContextHookType_EndFramePre;
		hook.Callback = [](ImGuiContext *, ImGuiContextHook *hook) {
			auto &server = *static_cast<ofxRemoteUIServer *>(hook->UserData);
			if (server.showBuiltInImGui && !server.headlessMode) server.drawBuiltInImGuiWindow();
		};
		hostImGuiFrameHook = ImGui::AddContextHook(context, &hook);

		hook.Type = ImGuiContextHookType_Shutdown;
		hook.Callback = [](ImGuiContext *, ImGuiContextHook *hook) {
			auto &server = *static_cast<ofxRemoteUIServer *>(hook->UserData);
			server.hostImGuiContext = nullptr;
			server.builtInImGuiGroupFont = nullptr;
		};
		hostImGuiShutdownHook = ImGui::AddContextHook(context, &hook);
		return;
	}

	if (!builtInImGuiContext) {
		ofxDearImGui::Settings settings;
		settings.docking = false;
		settings.viewports = true;
		settings.iniPath = "ofxRemoteUI-imgui.ini";
		if (!builtInImGui.setup(settings)) {
			showBuiltInImGui = false;
			showUI = true;
			builtInClient.setAlpha(1.f);
			builtInClient.clearLayout();
			return;
		}
		builtInImGuiContext = ImGui::GetCurrentContext();
		builtInImGuiScaleSetting();
		if (ofFile::doesFileExist("fonts/Rubik-Regular.ttf")) {
			builtInImGui.loadFont("fonts/Rubik-Regular.ttf", 17.f, true);
		}
		builtInImGuiGroupFont = loadBuiltInImGuiGroupFont();
		ImGui::StyleColorsDark();
		ImGui::GetStyle().FontScaleMain = .8f;
	}

	if (!builtInImGui.begin()) return;
	if (showBuiltInImGui) drawBuiltInImGuiWindow();
	builtInImGui.end();
}

void ofxRemoteUIServer::drawBuiltInImGuiWindow() {
	std::vector<RemoteUIServerCallBackArg> updates;
	std::string preset;
	std::string presetGroup;
	bool savePreset = false;

	const float scale = builtInImGuiScaleSetting();
	ImGui::SetNextWindowSize({660.f, 640.f}, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints({320.f * scale, 200.f * scale}, {FLT_MAX, FLT_MAX});
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * scale);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f * scale, 10.f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10.f * scale, 3.f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4.f * scale, 4.f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f * scale);
	ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 4.f * scale);

	if (ImGui::Begin("ofxRemoteUI Parameters", &showBuiltInImGui)) {
		// A secondary native viewport receives its keys through ImGui, outside the OF key event chain.
		if (ImGui::GetWindowViewport() != ImGui::GetMainViewport() &&
			ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput) {
			const bool larger = ImGui::IsKeyPressed(ImGuiKey_KeypadAdd) ||
				(ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_Equal));
			const bool smaller = ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract) ||
				(!ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_Minus));
			if (larger != smaller) adjustBuiltInImGuiScale(larger ? .1f : -.1f);
		}
		std::lock_guard<std::recursive_mutex> lock(dataMutex);

		auto drawPresets = [&](const std::string &group, const std::vector<std::string> &presets) {
			auto &selected = builtInImGuiSelectedPresets[group];
			const float saveWidth = ImGui::CalcTextSize("+").x + ImGui::GetStyle().FramePadding.x * 2.f;
			ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - saveWidth - ImGui::GetStyle().ItemSpacing.x));
			if (ImGui::BeginCombo("##presets", selected.empty() ? "Load preset" : selected.c_str())) {
				for (size_t i = 0; i < presets.size(); ++i) {
					ImGui::PushID(static_cast<int>(i));
					if (ImGui::Selectable(presets[i].c_str(), selected == presets[i])) {
						preset = presets[i];
						presetGroup = group;
					}
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			ImGui::SameLine();
			if (ImGui::Button("+")) {
				builtInImGuiPresetName[0] = '\0';
				ImGui::OpenPopup("Save preset");
			}
			ImGui::SetItemTooltip("Save %s preset", group.empty() ? "a global" : "a group");
			if (ImGui::BeginPopup("Save preset")) {
				ImGui::TextUnformatted(group.empty() ? "Save global preset" : group.c_str());
				if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
				ImGui::InputTextWithHint("##name", "Preset name", builtInImGuiPresetName, sizeof(builtInImGuiPresetName));
				const auto name = cleanCharsForFileSystem(ofTrim(builtInImGuiPresetName));
				const bool exists = std::find(presets.begin(), presets.end(), name) != presets.end();
				ImGui::BeginDisabled(name.empty());
				if (ImGui::Button(exists ? "Overwrite" : "Save")) {
					preset = name;
					presetGroup = group;
					savePreset = true;
					ImGui::CloseCurrentPopup();
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
		};

		if (ImGui::BeginTable("toolbar", 2, ImGuiTableFlags_SizingStretchSame)) {
			ImGui::TableNextColumn();
			ImGui::TextUnformatted("Global Presets");
			ImGui::PushID("global-presets");
			drawPresets("", presetsCached);
			ImGui::PopID();

			ImGui::TableNextColumn();
			ImGui::TextUnformatted("Filter Parameters");
			const float clearWidth = ImGui::CalcTextSize("Clear").x + ImGui::GetStyle().FramePadding.x * 2.f;
			ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - clearWidth - ImGui::GetStyle().ItemSpacing.x));
			ImGui::InputTextWithHint("##filter", "Search parameters", builtInImGuiFilter, sizeof(builtInImGuiFilter));
			ImGui::SameLine();
			if (ImGui::Button("Clear")) builtInImGuiFilter[0] = '\0';
			ImGui::EndTable();
		}
		ImGui::Separator();

		const std::string filter = ofToLower(builtInImGuiFilter);
		auto matches = [&](const std::string &value) {
			return filter.empty() || ofToLower(value).find(filter) != std::string::npos;
		};

		if (ImGui::BeginChild("parameters")) {
			std::vector<BuiltInImGuiGroup> groups;
			std::unordered_map<std::string, size_t> groupIndices;
			for (const auto &entry : orderedKeys) {
				const auto param = params.find(entry.second);
				if (param == params.end() || param->second.type == REMOTEUI_PARAM_UNKNOWN) continue;

				const auto &p = param->second;
				const auto index = groupIndices.emplace(p.group, groups.size());
				if (index.second) groups.push_back({p.group});
				auto &group = groups[index.first->second];
				if (p.type == REMOTEUI_PARAM_SPACER) group.header = &p;
				else group.params.push_back(&entry.second);
			}

			std::vector<const BuiltInImGuiGroup *> visibleGroups;
			size_t remainingRows = 0;
			for (auto &group : groups) {
				const auto &title = group.header ? group.header->stringVal : group.name;
				const bool wholeGroup = filter.empty() || (group.isNamed() && (matches(title) || matches(group.name)));
				if (!wholeGroup) {
					group.params.erase(std::remove_if(group.params.begin(), group.params.end(), [&](const std::string *name) {
						return !matches(*name) && !matches(params.at(*name).description);
					}), group.params.end());
					if (group.params.empty()) continue;
				}
				visibleGroups.push_back(&group);
				remainingRows += group.layoutRows();
			}

			// Keep groups intact and distribute their rows in registration order.
			// Use expanded heights so collapsing a group does not move the others.
			const float minimumColumnWidth = std::max(300.f, ImGui::GetFontSize() * 20.f);
			const int columnsThatFit = static_cast<int>(ImGui::GetContentRegionAvail().x / minimumColumnWidth);
			const int columnCount = std::max(1, std::min(columnsThatFit, static_cast<int>(visibleGroups.size())));
			if (columnCount > 1) ImGui::Columns(columnCount, "parameter-columns", false);

			int columnsRemaining = columnCount;
			size_t rowsInColumn = 0;
			for (size_t i = 0; i < visibleGroups.size(); ++i) {
				const auto &group = *visibleGroups[i];
				const size_t rows = group.layoutRows();
				if (rowsInColumn && columnsRemaining > 1) {
					const double targetRows = static_cast<double>(remainingRows) / columnsRemaining;
					const bool reserveGroups = visibleGroups.size() - i == static_cast<size_t>(columnsRemaining - 1);
					if (reserveGroups || rowsInColumn + rows * .5 >= targetRows) {
						ImGui::NextColumn();
						remainingRows -= rowsInColumn;
						rowsInColumn = 0;
						--columnsRemaining;
					}
				}
				rowsInColumn += rows;

				const auto groupMin = ImGui::GetCursorScreenPos();
				const float groupWidth = ImGui::GetContentRegionAvail().x;
				auto *draw = ImGui::GetWindowDrawList();
				ImDrawListSplitter groupLayers;
				groupLayers.Split(draw, 2);
				groupLayers.SetCurrentChannel(draw, 1);

				ImGui::PushID(group.name.c_str());
				bool expanded = true;
				if (group.isNamed() && ImGui::BeginTable("group-header", 2, ImGuiTableFlags_SizingStretchProp)) {
					const auto &title = group.header ? group.header->stringVal : group.name;
					ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 2.f);
					ImGui::TableSetupColumn("Presets", ImGuiTableColumnFlags_WidthStretch, 1.f);
					ImGui::TableNextColumn();
					if (group.header && group.header->a) {
						const auto &p = *group.header;
						ImGui::PushStyleColor(ImGuiCol_Header, {p.r / 340.f, p.g / 340.f, p.b / 340.f, p.a / 255.f});
						ImGui::PushStyleColor(ImGuiCol_HeaderHovered, {p.r / 300.f, p.g / 300.f, p.b / 300.f, p.a / 255.f});
						ImGui::PushStyleColor(ImGuiCol_HeaderActive, {p.r / 255.f, p.g / 255.f, p.b / 255.f, p.a / 255.f});
					}
					expanded = drawBuiltInImGuiGroupTitle(title, builtInImGuiGroupFont, !filter.empty());
					if (group.header && group.header->a) ImGui::PopStyleColor(3);

					ImGui::TableNextColumn();
					const auto list = groupPresetsCached.find(group.name);
					const std::vector<std::string> empty;
					drawPresets(group.name, list != groupPresetsCached.end() ? list->second : empty);
					ImGui::EndTable();
				}

				if (expanded) {
					for (const auto *name : group.params) {
						auto &stored = params.at(*name);
						auto live = stored;
						readParamValue(live);
						if (!drawBuiltInImGuiParam(*name, live)) continue;

						stored = std::move(live);
						syncPointerToParam(*name);
						RemoteUIServerCallBackArg event;
						event.action = CLIENT_UPDATED_PARAM;
						event.host = "localhost";
						event.paramName = *name;
						event.param = stored;
						updates.push_back(std::move(event));
					}
				}
				ImGui::PopID();

				groupLayers.SetCurrentChannel(draw, 0);
				const float groupBottom = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y;
				const auto *tint = group.header;
				if (!tint && !group.params.empty()) tint = &params.at(*group.params.front());
				const ImU32 fill = tint && tint->a
					? ImGui::GetColorU32(ImVec4(tint->r / 255.f, tint->g / 255.f, tint->b / 255.f, .18f))
					: ImGui::GetColorU32(ImGuiCol_ChildBg);
				draw->AddRectFilled(groupMin, {groupMin.x + groupWidth, groupBottom}, fill, 5.f * scale);
				groupLayers.Merge(draw);
				ImGui::Spacing();
			}
			if (columnCount > 1) ImGui::Columns(1);
			if (visibleGroups.empty()) ImGui::TextDisabled("%s", filter.empty() ? "No parameters shared" : "No matching parameters");
		}
		ImGui::EndChild();
	}
	ImGui::End();
	ImGui::PopStyleVar(5);
	ImGui::PopFont();

	if (!preset.empty()) {
		const bool global = presetGroup.empty();
		const auto path = std::string(OFXREMOTEUI_PRESET_DIR) + "/" + (global ? "" : presetGroup + "/") +
			preset + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
		RemoteUIServerCallBackArg event;
		event.msg = preset;
		event.group = presetGroup;
		if (savePreset) {
			if (global) saveToXML(path);
			else saveGroupToXML(path, presetGroup);
			refreshPresetsCache();
			event.action = global ? CLIENT_SAVED_PRESET : CLIENT_SAVED_GROUP_PRESET;
		} else {
			loadFromXML(path);
			if (global) lastChosenPreset = preset;
			event.action = global ? CLIENT_DID_SET_PRESET : CLIENT_DID_SET_GROUP_PRESET;
			if (!global) event.msg = presetGroup;
		}
		builtInImGuiSelectedPresets[presetGroup] = preset;
		updates.push_back(std::move(event));
	}

	// Callbacks can change the set of shared parameters, so invoke them after traversing it.
	for (auto &event : updates) {
		ofNotifyEvent(clientAction, event, this);
		if (callBack) callBack(event);
	}
}

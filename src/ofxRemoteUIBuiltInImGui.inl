#include "imgui_internal.h"

namespace {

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

bool editBuiltInImGuiParam(RemoteUIParam &p) {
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
			return ImGui::Checkbox("##value", &p.boolVal);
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
	const float controlWidth = std::max(1.f, width * .60f);
	const float gap = ImGui::GetStyle().ItemSpacing.x;
	if (p.a) {
		ImGui::GetWindowDrawList()->AddRectFilled(pos, {pos.x + width, pos.y + ImGui::GetFrameHeight()},
			ImGui::GetColorU32(ImVec4(p.r / 255.f, p.g / 255.f, p.b / 255.f, p.a / 255.f)), 5.f);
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
	const bool changed = editBuiltInImGuiParam(p);
	ImGui::PopStyleColor(tinted ? 5 : 3);

	ImGui::SameLine();
	ImGui::SetCursorScreenPos({pos.x + controlWidth + gap, pos.y});
	ImGui::AlignTextToFramePadding();
	ImGui::PushClipRect({pos.x + controlWidth + gap, pos.y}, {pos.x + width, pos.y + ImGui::GetFrameHeight()}, true);
	ImGui::TextUnformatted(name.c_str());
	ImGui::PopClipRect();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
		ImGui::SetTooltip("%s", p.description.empty() ? name.c_str() : p.description.c_str());
	}
	ImGui::PopID();
	return changed;
}

} // namespace

void ofxRemoteUIServer::detachBuiltInImGui() {
	if (!hostImGuiContext) return;
	ImGui::RemoveContextHook(hostImGuiContext, hostImGuiFrameHook);
	ImGui::RemoveContextHook(hostImGuiContext, hostImGuiShutdownHook);
	hostImGuiContext = nullptr;
}

void ofxRemoteUIServer::finishBuiltInImGui() {
	detachBuiltInImGui();
	builtInImGui.shutdown();
	builtInImGuiContext = nullptr;
}

void ofxRemoteUIServer::drawBuiltInImGui() {
	auto *context = ImGui::GetCurrentContext();
	if (context && context != builtInImGuiContext) {
		if (hostImGuiContext == context) return;

		// The app's draw callback normally finishes its frame before RemoteUI's draw callback.
		// Add the window before the host ends subsequent frames, using its input and renderer.
		detachBuiltInImGui();
		hostImGuiContext = context;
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
			static_cast<ofxRemoteUIServer *>(hook->UserData)->hostImGuiContext = nullptr;
		};
		hostImGuiShutdownHook = ImGui::AddContextHook(context, &hook);
		return;
	}

	if (!builtInImGuiContext) {
		ofxDearImGui::Settings settings;
		settings.docking = false;
		settings.iniPath = "ofxRemoteUI-imgui.ini";
		if (!builtInImGui.setup(settings)) {
			showBuiltInImGui = false;
			builtInClient.setAlpha(1.f);
			builtInClient.clearLayout();
			return;
		}
		builtInImGuiContext = ImGui::GetCurrentContext();
		if (ofFile::doesFileExist("fonts/Rubik-Regular.ttf")) {
			builtInImGui.loadFont("fonts/Rubik-Regular.ttf", 17.f, true);
		}
		ImGui::StyleColorsDark();
		ImGui::GetStyle().FontScaleMain = .8f;
	}

	if (!builtInImGui.begin()) return;
	drawBuiltInImGuiWindow();
	builtInImGui.end();
}

void ofxRemoteUIServer::drawBuiltInImGuiWindow() {
	std::vector<RemoteUIServerCallBackArg> updates;
	std::string preset;
	std::string presetGroup;
	bool savePreset = false;

	ImGui::SetNextWindowSize({660.f, 640.f}, ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints({320.f, 200.f}, {FLT_MAX, FLT_MAX});
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f, 10.f});
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10.f, 3.f});
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4.f, 4.f});
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f);
	ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 4.f);

	if (ImGui::Begin("ofxRemoteUI Parameters", &showBuiltInImGui)) {
		std::lock_guard<std::recursive_mutex> lock(dataMutex);
		syncAllPointersToParams();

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
					if (filter.empty()) expanded = ImGui::CollapsingHeader(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
					else ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_Leaf |
						ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_Bullet);
					if (group.header && group.header->a) ImGui::PopStyleColor(3);

					ImGui::TableNextColumn();
					const auto list = groupPresetsCached.find(group.name);
					const std::vector<std::string> empty;
					drawPresets(group.name, list != groupPresetsCached.end() ? list->second : empty);
					ImGui::EndTable();
				}

				if (expanded) {
					for (const auto *name : group.params) {
						auto &p = params.at(*name);
						if (!drawBuiltInImGuiParam(*name, p)) continue;
						syncPointerToParam(*name);
						RemoteUIServerCallBackArg event;
						event.action = CLIENT_UPDATED_PARAM;
						event.host = "localhost";
						event.paramName = *name;
						event.param = p;
						updates.push_back(std::move(event));
					}
				}
				ImGui::PopID();
				ImGui::Spacing();
			}
			if (columnCount > 1) ImGui::Columns(1);
			if (visibleGroups.empty()) ImGui::TextDisabled("%s", filter.empty() ? "No parameters shared" : "No matching parameters");
		}
		ImGui::EndChild();
	}
	ImGui::End();
	ImGui::PopStyleVar(5);

	if (!showBuiltInImGui) showUI = false;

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

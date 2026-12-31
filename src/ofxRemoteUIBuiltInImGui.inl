#include "ofxRemoteUIImGuiStyle.h"
#include "imgui_internal.h"
#include "ofAppGLFWWindow.h"
#include <GLFW/glfw3.h>
#include <sstream>

namespace {

constexpr char builtInImGuiWindowName[] = "ofxRemoteUI Parameters";

void prepareBuiltInImGuiPlacement(float scale) {
	auto *main = ImGui::GetMainViewport();
	auto *panel = ImGui::FindWindowByName(builtInImGuiWindowName);
	const bool detached = panel && panel->Viewport && panel->Viewport != main;

	// Borderless/fullscreen OF windows can sit above detached native windows on macOS.
	auto *host = dynamic_cast<ofAppGLFWWindow *>(ofGetWindowPtr());
	auto *native = host ? host->getGLFWWindow() : nullptr;
	const bool windowed = native && glfwGetWindowMonitor(native) == nullptr && glfwGetWindowAttrib(native, GLFW_DECORATED);
	bool draggingOutside = false;
	if (windowed && panel && ImGui::IsMousePosValid()) {
		const auto *moving = ImGui::GetCurrentContext()->MovingWindow;
		ImRect boundary(main->Pos, {main->Pos.x + main->Size.x, main->Pos.y + main->Size.y});
		boundary.Expand(16.f);
		draggingOutside = moving && moving->RootWindowDockTree == panel && !boundary.Contains(ImGui::GetMousePos());
	}
	const bool attach = !windowed || (!detached && !draggingOutside);
	if (attach) {
		if (!windowed && detached && panel->DockId) ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
		ImGui::SetNextWindowViewport(main->ID);
	}

	ImVec2 minimum(320.f * scale, 200.f * scale);
	ImVec2 maximum(FLT_MAX, FLT_MAX);
	if (attach && main->WorkSize.x > 0 && main->WorkSize.y > 0 && (!panel || !panel->DockId || detached)) {
		maximum = main->WorkSize;
		minimum = {std::min(minimum.x, maximum.x), std::min(minimum.y, maximum.y)};
		if (panel) {
			const ImVec2 pos(
				std::clamp(panel->Pos.x, main->WorkPos.x, main->WorkPos.x + std::max(0.f, maximum.x - panel->SizeFull.x)),
				std::clamp(panel->Pos.y, main->WorkPos.y, main->WorkPos.y + std::max(0.f, maximum.y - panel->SizeFull.y)));
			if (pos.x != panel->Pos.x || pos.y != panel->Pos.y) ImGui::SetNextWindowPos(pos);
		}
	}
	ImGui::SetNextWindowSizeConstraints(minimum, maximum);
}

constexpr char builtInImGuiSettingsType[] = "ofxRemoteUI";
constexpr char builtInImGuiSettingsEntry[] = "BuiltInClient";

struct BuiltInImGuiSettings {
	float scale = 1.f;
	float columnWidth = 300.f;
	float scrollWheelGain = 1.f;
	bool colorParamsUseHsv = false;
};

void readBuiltInImGuiSettings(BuiltInImGuiSettings &settings, const char *line) {
	float value;
	int enabled;
	if (std::sscanf(line, "Scale=%f", &value) == 1 && std::isfinite(value)) settings.scale = ofClamp(value, .7f, 1.7f);
	else if (std::sscanf(line, "ColumnWidth=%f", &value) == 1 && std::isfinite(value)) settings.columnWidth = ofClamp(value, 220.f, 500.f);
	else if (std::sscanf(line, "ScrollWheelGain=%f", &value) == 1 && std::isfinite(value)) settings.scrollWheelGain = ofClamp(value, .1f, 10.f);
	else if (std::sscanf(line, "ColorParamsUseHsv=%d", &enabled) == 1) settings.colorParamsUseHsv = enabled != 0;
}

BuiltInImGuiSettings &builtInImGuiSettings() {
	if (auto *handler = ImGui::FindSettingsHandler(builtInImGuiSettingsType)) {
		return *static_cast<BuiltInImGuiSettings *>(handler->UserData);
	}

	auto *context = ImGui::GetCurrentContext();
	auto *settings = new BuiltInImGuiSettings;
	// The host may have loaded its settings before RemoteUI registered its handler.
	if (!context->SettingsIniData.empty()) {
		std::istringstream input(context->SettingsIniData.c_str());
		const std::string header = std::string("[") + builtInImGuiSettingsType + "][" + builtInImGuiSettingsEntry + "]";
		bool inEntry = false;
		for (std::string line; std::getline(input, line);) {
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (!line.empty() && line.front() == '[') inEntry = line == header;
			else if (inEntry) readBuiltInImGuiSettings(*settings, line.c_str());
		}
	}

	ImGuiSettingsHandler handler;
	handler.TypeName = builtInImGuiSettingsType;
	handler.TypeHash = ImHashStr(handler.TypeName);
	handler.UserData = settings;
	handler.ReadOpenFn = [](ImGuiContext *, ImGuiSettingsHandler *handler, const char *name) -> void * {
		return std::strcmp(name, builtInImGuiSettingsEntry) == 0 ? handler->UserData : nullptr;
	};
	handler.ReadLineFn = [](ImGuiContext *, ImGuiSettingsHandler *, void *entry, const char *line) {
		readBuiltInImGuiSettings(*static_cast<BuiltInImGuiSettings *>(entry), line);
	};
	handler.WriteAllFn = [](ImGuiContext *, ImGuiSettingsHandler *handler, ImGuiTextBuffer *out) {
		const auto &s = *static_cast<BuiltInImGuiSettings *>(handler->UserData);
		out->appendf("[%s][%s]\nScale=%.3f\nColumnWidth=%.1f\nScrollWheelGain=%.2f\nColorParamsUseHsv=%d\n\n",
			handler->TypeName, builtInImGuiSettingsEntry, s.scale, s.columnWidth, s.scrollWheelGain, s.colorParamsUseHsv);
	};
	ImGui::AddSettingsHandler(&handler);
	ImGuiContextHook cleanup;
	cleanup.Type = ImGuiContextHookType_Shutdown;
	cleanup.UserData = settings;
	cleanup.Callback = [](ImGuiContext *, ImGuiContextHook *hook) { delete static_cast<BuiltInImGuiSettings *>(hook->UserData); };
	ImGui::AddContextHook(context, &cleanup);
	return *settings;
}

float &builtInImGuiScaleSetting() { return builtInImGuiSettings().scale; }

void adjustBuiltInImGuiScale(float delta) {
	auto &scale = builtInImGuiScaleSetting();
	const float updated = ofClamp(scale + delta, .7f, 1.7f);
	if (updated == scale) return;
	scale = updated;
	ImGui::MarkIniSettingsDirty();
}


enum class BuiltInImGuiParamAction { None, Edit, RestoreLaunch, Undo, ToggleWatch };
enum class BuiltInImGuiPresetAction { Load, Save, Delete };

struct BuiltInImGuiParamEdit {
	BuiltInImGuiParamAction action = BuiltInImGuiParamAction::None;
	bool active = false;
	bool activated = false;
};

bool copyBuiltInImGuiValue(RemoteUIParam &target, const RemoteUIParam &source) {
	if (target.type != source.type) return false;
	switch (target.type) {
		case REMOTEUI_PARAM_FLOAT: target.floatVal = source.floatVal; break;
		case REMOTEUI_PARAM_INT:
		case REMOTEUI_PARAM_ENUM: target.intVal = source.intVal; break;
		case REMOTEUI_PARAM_BOOL: target.boolVal = source.boolVal; break;
		case REMOTEUI_PARAM_STRING: target.stringVal = source.stringVal; break;
		case REMOTEUI_PARAM_COLOR:
			target.redVal = source.redVal;
			target.greenVal = source.greenVal;
			target.blueVal = source.blueVal;
			target.alphaVal = source.alphaVal;
			break;
		default: return false;
	}
	return true;
}

RemoteUIParam builtInImGuiSnapshot(const RemoteUIParam &live) {
	RemoteUIParam snapshot;
	snapshot.type = live.type;
	copyBuiltInImGuiValue(snapshot, live);
	return snapshot;
}

bool restoreBuiltInImGuiSnapshot(RemoteUIParam &live, const RemoteUIParam &snapshot) {
	if (!copyBuiltInImGuiValue(live, snapshot)) return false;
	if (live.type == REMOTEUI_PARAM_FLOAT && live.minFloat < live.maxFloat) {
		live.floatVal = std::clamp(live.floatVal, live.minFloat, live.maxFloat);
	} else if ((live.type == REMOTEUI_PARAM_INT || live.type == REMOTEUI_PARAM_ENUM) && live.minInt < live.maxInt) {
		live.intVal = std::clamp(live.intVal, live.minInt, live.maxInt);
	}
	return true;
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

bool editBuiltInImGuiParam(RemoteUIParam &p, float controlWidth, bool useHsv) {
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
			if (!ImGui::ColorEdit4("##value", rgba, ImGuiColorEditFlags_AlphaBar | (useHsv ? ImGuiColorEditFlags_DisplayHSV : ImGuiColorEditFlags_DisplayRGB))) return false;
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

BuiltInImGuiParamEdit drawBuiltInImGuiParam(const std::string &name, RemoteUIParam &p, bool canRestore, bool canUndo, bool watched, bool useHsv) {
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
	BuiltInImGuiParamEdit edit;
	if (editBuiltInImGuiParam(p, controlWidth, useHsv)) edit.action = BuiltInImGuiParamAction::Edit;
	edit.active = ImGui::IsItemActive();
	edit.activated = ImGui::IsItemActivated();
	ImGui::PopStyleColor(tinted ? 5 : 3);

	ImGui::SameLine();
	const ImVec2 labelPos(pos.x + controlWidth + gap, pos.y);
	const float rowHeight = ImGui::GetFrameHeight();
	ImGui::SetCursorScreenPos(labelPos);
	ImGui::Dummy({controlWidth, rowHeight});
	auto *draw = ImGui::GetWindowDrawList();
	draw->PushClipRect(labelPos, {pos.x + width, pos.y + rowHeight}, true);
	const float markerRadius = ImGui::GetFontSize() * .15f;
	if (watched) {
		const ImVec4 markerColor(.35f + .55f * p.r / 255.f, .35f + .55f * p.g / 255.f, .35f + .55f * p.b / 255.f, 1.f);
		draw->AddCircleFilled({labelPos.x + markerRadius, pos.y + rowHeight * .5f}, markerRadius, ImGui::GetColorU32(markerColor));
	}
	const float labelX = labelPos.x + (watched ? markerRadius * 2.f + gap : 0.f);
	draw->AddText({labelX, pos.y + ImGui::GetStyle().FramePadding.y}, ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
	draw->PopClipRect();
	const bool labelHovered = ImGui::IsItemHovered();
	const bool rowHovered = ImGui::IsWindowHovered() &&
		ImGui::IsMouseHoveringRect(pos, {pos.x + width, pos.y + rowHeight});
	if ((labelHovered || (rowHovered && p.type != REMOTEUI_PARAM_COLOR)) && ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
		ImGui::OpenPopup("parameter-actions");
	}
	if (ImGui::BeginPopup("parameter-actions")) {
		if (ImGui::MenuItem("Restore Launch Value", nullptr, false, canRestore)) edit.action = BuiltInImGuiParamAction::RestoreLaunch;
		if (ImGui::MenuItem("Undo Last Edit", nullptr, false, canUndo)) edit.action = BuiltInImGuiParamAction::Undo;
		ImGui::Separator();
		if (ImGui::MenuItem("Watch parameter on screen", nullptr, watched)) edit.action = BuiltInImGuiParamAction::ToggleWatch;
		ImGui::EndPopup();
	} else if (labelHovered) {
		drawBuiltInImGuiParamTooltip(name, p);
	}
	ImGui::PopID();
	return edit;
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
		auto &style = ImGui::GetStyle();
		style.FontScaleMain = .8f;
		for (const auto &[color, value] : ofxRemoteUIImGuiStyle::dockColors(ofxRemoteUIImGuiStyle::defaultWindowColor())) {
			style.Colors[color] = value;
		}
	}

	if (!builtInImGui.begin()) return;
	if (showBuiltInImGui) {
		ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoDockingOverCentralNode);
		drawBuiltInImGuiWindow();
	}
	builtInImGui.end();
}

void ofxRemoteUIServer::drawBuiltInImGuiWindow() {
	std::vector<RemoteUIServerCallBackArg> updates;
	std::string preset;
	std::string presetGroup;
	bool saveSettings = false;
	auto presetAction = BuiltInImGuiPresetAction::Load;
	auto captureValues = [&](const std::string &group) {
		BuiltInImGuiValues result;
		for (const auto &[name, stored] : params) {
			if (stored.type == REMOTEUI_PARAM_SPACER || stored.type == REMOTEUI_PARAM_UNKNOWN ||
				(!group.empty() && stored.group != group)) continue;
			auto live = stored;
			readParamValue(live);
			result.emplace(name, builtInImGuiSnapshot(live));
		}
		return result;
	};
	auto commitValue = [&](const std::string &name, RemoteUIParam &stored, RemoteUIParam live) {
		stored = std::move(live);
		syncPointerToParam(name);
		RemoteUIServerCallBackArg event;
		event.action = CLIENT_UPDATED_PARAM;
		event.host = "localhost";
		event.paramName = name;
		event.param = stored;
		updates.push_back(std::move(event));
	};

	auto &settings = builtInImGuiSettings();
	const float scale = settings.scale;
	ImGui::SetNextWindowSize({660.f, 640.f}, ImGuiCond_FirstUseEver);
	prepareBuiltInImGuiPlacement(scale);
	const auto background = ofxRemoteUIImGuiStyle::defaultWindowColor();
	const ofxRemoteUIImGuiStyle::WindowPalette palette(background);
	const auto menuBar = ofxRemoteUIImGuiStyle::menuBarColor(background);
	const auto popup = palette.tone(.1f);
	ImGui::PushStyleColor(ImGuiCol_WindowBg, background);
	ImGui::PushStyleColor(ImGuiCol_PopupBg, popup);
	ImGui::PushStyleColor(ImGuiCol_Border, ofxRemoteUIImGuiStyle::menuBorderColor(popup));
	const auto dockColors = ofxRemoteUIImGuiStyle::dockColors(background);
	for (const auto &[color, value] : dockColors) ImGui::PushStyleColor(color, value);
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.94f, .94f, .94f, 1.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBg, palette.tone(.23f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, palette.tone(.34f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, palette.tone(.40f));
	ImGui::PushStyleColor(ImGuiCol_Button, palette.tone(.29f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.tone(.40f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.tone(.48f));
	ImGui::PushStyleColor(ImGuiCol_Header, palette.tone(.30f));
	ImGui::PushStyleColor(ImGuiCol_HeaderHovered, palette.tone(.40f));
	ImGui::PushStyleColor(ImGuiCol_HeaderActive, palette.tone(.48f));
	ImGui::PushStyleColor(ImGuiCol_CheckboxSelectedBg, palette.tone(.32f));
	ImGui::PushStyleColor(ImGuiCol_CheckMark, palette.tone(.98f));
	ImGui::PushStyleColor(ImGuiCol_ResizeGrip, palette.tone(.30f, .7f));
	ImGui::PushStyleColor(ImGuiCol_ResizeGripHovered, palette.tone(.40f, .85f));
	ImGui::PushStyleColor(ImGuiCol_ResizeGripActive, palette.tone(.50f));
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * scale);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10.f * scale, 10.f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10.f * scale, 3.f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4.f * scale, 4.f * scale});
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.f * scale);
	ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding, 4.f * scale);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
	ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
	ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.f * scale);
	ImGui::PushStyleVar(ImGuiStyleVar_MenuItemRounding, 5.f * scale);

	// Only the parameter list scrolls; keep the controls fixed in the docked panel.
	if (ImGui::Begin(builtInImGuiWindowName, &showBuiltInImGui,
		ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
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

		auto drawPresets = [&](const std::string &group, const std::vector<std::string> &presets, const RemoteUIParam *tint) {
			auto &selected = builtInImGuiSelectedPresets[group];
			const bool hasSelected = std::find(presets.begin(), presets.end(), selected) != presets.end();
			const auto spacing = ImGui::GetStyle().ItemSpacing.x;
			const float buttonWidth = std::max(ImGui::CalcTextSize("+").x, ImGui::CalcTextSize("-").x) +
				ImGui::GetStyle().FramePadding.x * 2.f;
			const auto color = [tint](float base, float amount) {
				return ImVec4(base + tint->r / 255.f * amount, base + tint->g / 255.f * amount,
					base + tint->b / 255.f * amount, 1.f);
			};
			if (tint) {
				ImGui::PushStyleColor(ImGuiCol_FrameBg, color(.12f, .32f));
				ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, color(.16f, .38f));
				ImGui::PushStyleColor(ImGuiCol_FrameBgActive, color(.20f, .42f));
				ImGui::PushStyleColor(ImGuiCol_Button, color(.16f, .40f));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(.20f, .48f));
			}
			ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - 2.f * (buttonWidth + spacing)));
			if (ImGui::BeginCombo("##presets", hasSelected ? selected.c_str() : "Load preset")) {
				for (size_t i = 0; i < presets.size(); ++i) {
					ImGui::PushID(static_cast<int>(i));
					if (ImGui::Selectable(presets[i].c_str(), selected == presets[i])) {
						preset = presets[i];
						presetGroup = group;
						presetAction = BuiltInImGuiPresetAction::Load;
					}
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			if (tint) ImGui::PopStyleColor(5);
			const auto presetButton = [&](const char *label) {
				if (tint) ofxRemoteUIImGuiStyle::pushGroupButtonColors(tint->r / 255.f, tint->g / 255.f, tint->b / 255.f);
				const bool pressed = ImGui::Button(label, {buttonWidth, 0.f});
				if (tint) ImGui::PopStyleColor(3);
				return pressed;
			};
			ImGui::SameLine();
			if (presetButton("+")) {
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
					presetAction = BuiltInImGuiPresetAction::Save;
					ImGui::CloseCurrentPopup();
				}
				ImGui::EndDisabled();
				ImGui::SameLine();
				if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
				ImGui::EndPopup();
			}
			ImGui::SameLine();
			ImGui::BeginDisabled(!hasSelected);
			if (presetButton("-")) ImGui::OpenPopup("Delete preset");
			ImGui::EndDisabled();
			ImGui::SetItemTooltip("Delete the selected preset");
			if (ImGui::BeginPopup("Delete preset")) {
				ImGui::Text("Delete \"%s\"?", selected.c_str());
				ImGui::BeginDisabled(!hasSelected);
				if (ImGui::Button("Delete")) {
					preset = selected;
					presetGroup = group;
					presetAction = BuiltInImGuiPresetAction::Delete;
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
			ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(menuBar));
			ImGui::TextUnformatted("Global Presets");
			ImGui::PushID("global-presets");
			drawPresets("", presetsCached, nullptr);
			ImGui::PopID();

			ImGui::TableNextColumn();
			ImGui::TextUnformatted("Filter Parameters");
			const auto &style = ImGui::GetStyle();
			const float clearWidth = ImGui::CalcTextSize("Clear").x + style.FramePadding.x * 2.f;
			const char *descriptionLabel = "Desc.";
			const float checkboxWidth = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(descriptionLabel).x;
			ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - clearWidth - checkboxWidth - style.ItemSpacing.x * 2.f));
			// ImGui maps Cmd to ImGuiMod_Ctrl on macOS.
			ImGui::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_F, ImGuiInputFlags_RouteGlobal);
			ImGui::InputTextWithHint("##filter", "Search parameters", builtInImGuiFilter, sizeof(builtInImGuiFilter));
			ImGui::SameLine();
			ImGui::Checkbox(descriptionLabel, &builtInImGuiSearchDescriptions);
			ImGui::SetItemTooltip("Include parameter descriptions in the search");
			ImGui::SameLine();
			if (ImGui::Button("Clear")) builtInImGuiFilter[0] = '\0';
			ImGui::EndTable();
		}
		ImGui::Separator();

		builtInImGuiSearch.setQuery(builtInImGuiFilter, params.size());
		const bool filtering = !builtInImGuiSearch.empty();

		std::vector<BuiltInImGuiGroup> groups;
		std::unordered_map<std::string, size_t> groupIndices;
		bool gestureActive = false;
		const auto &layout = ImGui::GetStyle();
		const float frameHeight = ImGui::GetFrameHeight();
		const float slotHeight = (ImGui::GetTextLineHeight() + frameHeight) * .5f;
		const float slotInset = (frameHeight - slotHeight) * .5f;
		// The flat slot buttons inherit the collapse button's text baseline on this line.
		const float footerRowHeight = std::max(frameHeight, slotInset + slotHeight + layout.FramePadding.y);
		const float footerHeight = std::ceil(footerRowHeight + std::max(1.f, layout.SeparatorSize) + 2.f * layout.ItemSpacing.y);
		if (ImGui::BeginChild("parameters", {0.f, -footerHeight}, 0, ImGuiWindowFlags_NoScrollWithMouse)) {
			if (ImGui::IsWindowHovered() && !ImGui::GetIO().KeyShift && ImGui::GetIO().MouseWheel != 0.f) {
				const float step = std::floor(std::min(5.f * ImGui::GetFontSize(), ImGui::GetWindowHeight() * .67f));
				ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseWheel * step * settings.scrollWheelGain);
			}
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
				const bool wholeGroup = !filtering || (group.isNamed() &&
					(builtInImGuiSearch.matches(title) || builtInImGuiSearch.matches(group.name)));
				if (!wholeGroup) {
					group.params.erase(std::remove_if(group.params.begin(), group.params.end(), [&](const std::string *name) {
						return !builtInImGuiSearch.matches(*name) &&
							(!builtInImGuiSearchDescriptions || !builtInImGuiSearch.matches(params.at(*name).description));
					}), group.params.end());
					if (group.params.empty()) continue;
				}
				visibleGroups.push_back(&group);
				remainingRows += group.layoutRows();
			}

			// Keep groups intact and distribute their rows in registration order.
			// Use expanded heights so collapsing a group does not move the others.
			const float minimumColumnWidth = settings.columnWidth * scale;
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
					ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1.f);
					ImGui::TableSetupColumn("Presets", ImGuiTableColumnFlags_WidthStretch, 1.f);
					ImGui::TableNextColumn();
					if (group.header && group.header->a) {
						const auto &p = *group.header;
						ImGui::PushStyleColor(ImGuiCol_Header, {p.r / 340.f, p.g / 340.f, p.b / 340.f, p.a / 255.f});
						ImGui::PushStyleColor(ImGuiCol_HeaderHovered, {p.r / 300.f, p.g / 300.f, p.b / 300.f, p.a / 255.f});
						ImGui::PushStyleColor(ImGuiCol_HeaderActive, {p.r / 255.f, p.g / 255.f, p.b / 255.f, p.a / 255.f});
					}
					if (!filtering) ImGui::SetNextItemOpen(!builtInImGuiCollapsedGroups.count(group.name), ImGuiCond_Always);
					expanded = drawBuiltInImGuiGroupTitle(title, builtInImGuiGroupFont, filtering);
					if (!filtering && ImGui::IsItemToggledOpen()) {
						if (expanded) builtInImGuiCollapsedGroups.erase(group.name);
						else builtInImGuiCollapsedGroups.insert(group.name);
					}
					if (group.header && group.header->a) ImGui::PopStyleColor(3);

					ImGui::TableNextColumn();
					const auto list = groupPresetsCached.find(group.name);
					const std::vector<std::string> empty;
					drawPresets(group.name, list != groupPresetsCached.end() ? list->second : empty, group.header);
					ImGui::EndTable();
				}

				if (expanded && !group.params.empty()) {
					auto *columns = ImGui::GetCurrentWindow()->DC.CurrentColumns;
					const float columnStart = columns ? columns->LineMinY : 0.f;
					ImGuiListClipper clipper;
					clipper.Begin(static_cast<int>(group.params.size()));
					while (clipper.Step()) {
						for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
							const auto *name = group.params[row];
							auto &stored = params.at(*name);
							auto live = stored;
							readParamValue(live);
							const auto before = live;
							const auto launch = builtInImGuiLaunchValues.find(*name);
							const auto undo = builtInImGuiUndoValues.find(*name);
							const bool watched = std::find(paramsToWatch.begin(), paramsToWatch.end(), *name) != paramsToWatch.end();
							const auto edit = drawBuiltInImGuiParam(*name, live, launch != builtInImGuiLaunchValues.end(),
								undo != builtInImGuiUndoValues.end(), watched, settings.colorParamsUseHsv);
							if (edit.action == BuiltInImGuiParamAction::ToggleWatch) {
								if (watched) removeParamWatch(*name);
								else watchParamOnScreen(*name);
								continue;
							}
							const bool sameGesture = edit.active && !edit.activated && builtInImGuiUndoGesture == *name;
							gestureActive |= sameGesture;
							if (edit.action == BuiltInImGuiParamAction::None) continue;
							if (edit.action == BuiltInImGuiParamAction::RestoreLaunch) restoreBuiltInImGuiSnapshot(live, launch->second);
							if (edit.action == BuiltInImGuiParamAction::Undo) {
								restoreBuiltInImGuiSnapshot(live, undo->second);
								builtInImGuiUndoValues.erase(undo);
							}
							if (live.isEqualTo(before)) continue;
							if (edit.action != BuiltInImGuiParamAction::Undo && !sameGesture) {
								builtInImGuiUndoValues[*name] = builtInImGuiSnapshot(before);
							}
							if (edit.active && edit.action == BuiltInImGuiParamAction::Edit) {
								builtInImGuiUndoGesture = *name;
								gestureActive = true;
							}
							commitValue(*name, stored, std::move(live));
						}
					}
					// Clipper seeks update the legacy column's current line start.
					// The next column still needs to start at the top of the list.
					if (columns) columns->LineMinY = columnStart;
				}
				ImGui::PopID();

				groupLayers.SetCurrentChannel(draw, 0);
				const float groupBottom = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y;
				const auto *tint = group.header;
				if (!tint && !group.params.empty()) tint = &params.at(*group.params.front());
				const ImU32 fill = tint && tint->a
					? ImGui::GetColorU32(ImVec4(tint->r / 255.f, tint->g / 255.f, tint->b / 255.f, .18f))
					: ImGui::GetColorU32(ImGuiCol_ChildBg);
				const ImVec2 groupMax(groupMin.x + groupWidth, groupBottom);
				if (ImGui::IsRectVisible(groupMin, groupMax)) draw->AddRectFilled(groupMin, groupMax, fill, 5.f * scale);
				groupLayers.Merge(draw);
				ImGui::Spacing();
			}
			if (columnCount > 1) ImGui::Columns(1);
			if (visibleGroups.empty()) ImGui::TextDisabled("%s", !filtering ? "No parameters shared" : "No matching parameters");
		}
		ImGui::EndChild();
		if (!gestureActive) builtInImGuiUndoGesture.clear();

		ImGui::Separator();
		const bool hasGroups = std::any_of(groups.begin(), groups.end(), [](const auto &group) { return group.isNamed(); });
		const bool allCollapsed = hasGroups && std::all_of(groups.begin(), groups.end(), [&](const auto &group) {
			return !group.isNamed() || builtInImGuiCollapsedGroups.count(group.name) > 0;
		});
		ImGui::BeginDisabled(!hasGroups);
		if (ImGui::Button(allCollapsed ? "Expand all" : "Collapse all")) {
			builtInImGuiCollapsedGroups.clear();
			if (!allCollapsed) {
				for (const auto &group : groups) {
					if (group.isNamed()) builtInImGuiCollapsedGroups.insert(group.name);
				}
			}
		}
		ImGui::EndDisabled();

		ImGui::SameLine();
	if (ImGui::Button("Save")) saveSettings = true;
	ImGui::SetItemTooltip("Save current values to the default XML");
	ImGui::SameLine();
		if (ImGui::Button("Settings")) ImGui::OpenPopup("RemoteUI settings");
		const float controlsEnd = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
		if (ImGui::BeginPopup("RemoteUI settings")) {
			float percent = settings.scale * 100.f;
			bool changed = ImGui::SliderFloat("UI Scale", &percent, 70.f, 170.f, "%.0f%%");
			if (changed) settings.scale = percent / 100.f;
			changed |= ImGui::SliderFloat("Column width", &settings.columnWidth, 220.f, 500.f, "%.0f px");
			changed |= ImGui::SliderFloat("Scroll wheel gain", &settings.scrollWheelGain, .1f, 10.f, "%.1fx");
			changed |= ImGui::Checkbox("Show color parameters as HSVA", &settings.colorParamsUseHsv);
			if (changed) ImGui::MarkIniSettingsDirty();
			ImGui::EndPopup();
		}

		const auto slotCount = builtInImGuiSlots.size();
		const float slotGap = std::round(3.f * scale);
		const float slotsStart = ImGui::GetCursorPosX();
		const float available = ImGui::GetContentRegionAvail().x;
		const float collapseEnd = controlsEnd;
		const float slotsAvail = std::max(1.f, slotsStart + available - collapseEnd - slotGap * slotCount);
		const float slotWidth = std::min(slotHeight, slotsAvail / slotCount);
		const float slotsWidth = slotWidth * slotCount + slotGap * (slotCount - 1);
		ImGui::SameLine(slotsStart + available - slotsWidth);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + slotInset);
		const float slotY = ImGui::GetCursorPosY();
		for (size_t i = 0; i < slotCount; ++i) {
			if (i > 0) {
				ImGui::SameLine(0.f, slotGap);
				ImGui::SetCursorPosY(slotY);
			}
			ImGui::PushID(static_cast<int>(i));
			auto &slot = builtInImGuiSlots[i];
			const bool filled = !slot.empty();
			const auto label = filled ? std::to_string(i + 1) + "###slot" : "###slot";
			if (ofxRemoteUIImGuiStyle::drawSlotButton(label.c_str(), {slotWidth, slotHeight},
				ImGui::GetStyle().FontSizeBase * scale, filled, true)) {
				if (!filled) {
					slot = captureValues("");
				} else {
					for (const auto &[name, saved] : slot) {
						const auto found = params.find(name);
						if (found == params.end()) continue;
						auto live = found->second;
						readParamValue(live);
						const auto before = live;
						if (restoreBuiltInImGuiSnapshot(live, saved) && !live.isEqualTo(before)) {
							builtInImGuiUndoValues[name] = builtInImGuiSnapshot(before);
							commitValue(name, found->second, std::move(live));
						}
					}
				}
			}
			if (filled && ImGui::BeginPopupContextItem("slot-actions")) {
				if (ImGui::MenuItem("Delete slot")) slot.clear();
				ImGui::EndPopup();
			} else {
				if (filled) ImGui::SetItemTooltip("Load slot %zu (%zu parameters)\nRight-click to delete", i + 1, slot.size());
				else ImGui::SetItemTooltip("Capture all current values in slot %zu until quit", i + 1);
			}
			ImGui::PopID();
		}
	}
	ImGui::End();
	ImGui::PopStyleVar(10);
	ImGui::PopStyleColor(18 + static_cast<int>(dockColors.size()));
	ImGui::PopFont();

	if (saveSettings) saveToXML(OFXREMOTEUI_SETTINGS_FILENAME);

	if (!preset.empty() && presetAction == BuiltInImGuiPresetAction::Delete) {
		deleteBuiltInPreset(preset, presetGroup);
	} else if (!preset.empty()) {
		const bool global = presetGroup.empty();
		const auto path = std::string(OFXREMOTEUI_PRESET_DIR) + "/" + (global ? "" : presetGroup + "/") +
			preset + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
		RemoteUIServerCallBackArg event;
		event.msg = preset;
		event.group = presetGroup;
		if (presetAction == BuiltInImGuiPresetAction::Save) {
			if (global) saveToXML(path);
			else saveGroupToXML(path, presetGroup);
			refreshPresetsCache();
			event.action = global ? CLIENT_SAVED_PRESET : CLIENT_SAVED_GROUP_PRESET;
		} else {
			std::lock_guard<std::recursive_mutex> lock(dataMutex);
			const auto before = captureValues(presetGroup);
			loadFromXML(path);
			const auto after = captureValues(presetGroup);
			for (const auto &[name, previous] : before) {
				const auto current = after.find(name);
				if (current != after.end() && previous.type == current->second.type && !previous.isEqualTo(current->second)) {
					builtInImGuiUndoValues[name] = previous;
				}
			}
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

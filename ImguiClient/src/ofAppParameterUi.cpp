#include <GLFW/glfw3.h>
#include "ofxRemoteUIImGuiStyle.h"
#include "ofApp.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "ofAppImGuiHelpers.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>
#include <mutex>
#include <type_traits>

using namespace ofAppImGuiHelpers;

static void drawTimelineSparkline(ImDrawList &draw, const FloatTimeline &curve, ImVec2 min, ImVec2 max,
	double position, bool playing, bool hovered, bool held, bool focused) {
	const float iconWidth = ImGui::GetTextLineHeight() * .96f;
	const float rounding = ImGui::GetStyle().FrameRounding;
	const auto background = held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered;
	const ImU32 fill = hovered || held || focused ? ImGui::GetColorU32(background) : ImGui::GetColorU32(ImVec4(0.f, 0.f, 0.f, .22f));
	draw.AddRectFilled(min, max, fill, rounding);

	const ImU32 iconColor = ImGui::GetColorU32(ImGuiCol_Text);
	const float iconX = min.x + iconWidth * .5f, iconY = (min.y + max.y) * .5f;
	const float radius = ImGui::GetTextLineHeight() * .20f;
	if (playing) {
		const float bar = std::max(1.f, radius * .55f);
		draw.AddRectFilled(ImVec2(iconX - radius, iconY - radius), ImVec2(iconX - radius + bar, iconY + radius), iconColor, .5f);
		draw.AddRectFilled(ImVec2(iconX + radius - bar, iconY - radius), ImVec2(iconX + radius, iconY + radius), iconColor, .5f);
	} else {
		draw.AddTriangleFilled(ImVec2(iconX - radius * .65f, iconY - radius), ImVec2(iconX + radius, iconY),
			ImVec2(iconX - radius * .65f, iconY + radius), iconColor);
	}

	const float plotLeft = min.x + iconWidth + 1.f, plotRight = max.x - 2.f;
	if (plotRight <= plotLeft) return;

	// Keep the cost proportional to the preview width even for a densely keyed curve.
	std::array<ImVec2, 64> points;
	std::array<double, 64> values;
	const int count = std::clamp(int(plotRight - plotLeft), 8, int(values.size()));
	for (int i = 0; i < count; ++i)
		values[i] = curve.sample(curve.duration * i / (count - 1));

	const auto [low, high] = std::minmax_element(values.begin(), values.begin() + count);
	constexpr float inset = 2.f;
	for (int i = 0; i < count; ++i) {
		const float fraction = *high > *low ? float((values[i] - *low) / (*high - *low)) : .5f;
		points[i] = ImVec2(std::lerp(plotLeft, plotRight, float(i) / (count - 1)),
			std::lerp(max.y - inset, min.y + inset, fraction));
	}
	draw.AddPolyline(points.data(), count, ImGui::GetColorU32(playing ? ImGuiCol_SliderGrabActive : ImGuiCol_Text, playing ? 1.f : .65f), playing ? 1.6f : 1.2f);
	const float head = std::lerp(plotLeft, plotRight, float(std::clamp(position / curve.duration, 0.0, 1.0)));
	draw.AddLine(ImVec2(head, min.y + 1.f), ImVec2(head, max.y - 1.f), ImGui::ColorConvertFloat4ToU32(ImVec4(1, 1, 1, playing ? 0.6f : 0.3f)), 1.2f);
}

static float sliderGrabHeight(float frameHeight) {
	// ImGui insets horizontal slider grabs by two pixels on each edge.
	return std::max(1.f, frameHeight - 4.f);
}

template <typename DrawControl>
static bool drawControlAtHeight(float height, float y, DrawControl drawControl) {
	ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, y));
	const float fontScale = std::min(1.f, std::floor(height) / ImGui::GetFontSize());
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * fontScale);
	ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, std::max(0.f, (height - ImGui::GetFontSize()) * .5f));
	const bool activated = drawControl();
	ImGui::PopStyleVar();
	ImGui::PopFont();
	return activated;
}

static bool drawColorEditor(float color[4], float width, bool useHsv) {
	const auto &style = ImGui::GetStyle();
	const float height = ImGui::GetFrameHeight();
	const float spacing = style.ItemInnerSpacing.x;
	const float swatchWidth = std::clamp(width - 4.f * (1.f + spacing), 1.f, 2.f * height);
	const auto options = ImGui::GetIO().ConfigColorEditFlags;
	bool changed = false;

	auto drawChannels = [&] {
		ImGui::PushFont(nullptr, style.FontSizeBase * .83f);
		ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, std::max(0.f, (height - ImGui::GetFontSize()) * .5f));
		ImGui::SetNextItemWidth(std::max(1.f, width - swatchWidth - spacing));
		changed |= ImGui::ColorEdit4("##value", color, ImGuiColorEditFlags_NoSmallPreview |
			(useHsv ? ImGuiColorEditFlags_DisplayHSV : ImGuiColorEditFlags_DisplayRGB));
		ImGui::PopStyleVar();
		ImGui::PopFont();
	};
	auto drawSwatch = [&] {
		const auto previewFlags = options & (ImGuiColorEditFlags_AlphaOpaque | ImGuiColorEditFlags_AlphaNoBg |
			ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop);
		const bool clicked = ImGui::ColorButton("##color-swatch", ImVec4(color[0], color[1], color[2], color[3]), previewFlags, ImVec2(swatchWidth, height));
		const ImGuiID originalIds[] = {
			ImGui::GetID("##original-red"), ImGui::GetID("##original-green"),
			ImGui::GetID("##original-blue"), ImGui::GetID("##original-alpha")
		};
		ImGuiStorage *storage = ImGui::GetStateStorage();
		if (clicked) {
			for (int i = 0; i < 4; ++i) storage->SetFloat(originalIds[i], color[i]);
			ImGui::OpenPopup("##color-picker");
			ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + style.ItemSpacing.y));
		}
		if (!(previewFlags & ImGuiColorEditFlags_NoDragDrop) && ImGui::BeginDragDropTarget()) {
			const ImGuiPayload *payload = ImGui::AcceptDragDropPayload(IMGUI_PAYLOAD_TYPE_COLOR_4F);
			if (!payload) payload = ImGui::AcceptDragDropPayload(IMGUI_PAYLOAD_TYPE_COLOR_3F);
			if (payload) {
				std::memcpy(color, payload->Data, payload->DataSize);
				changed = true;
			}
			ImGui::EndDragDropTarget();
		}
		if (ImGui::BeginPopup("##color-picker")) {
			float original[4];
			for (int i = 0; i < 4; ++i) original[i] = storage->GetFloat(originalIds[i], color[i]);
			ImGui::SetNextItemWidth(height * 12.f);
			changed |= ImGui::ColorPicker4("##picker", color, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoLabel |
				ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHSV | ImGuiColorEditFlags_DisplayHex, original);
			ImGui::EndPopup();
		}
	};

	if (style.ColorButtonPosition == ImGuiDir_Left) {
		drawSwatch();
		ImGui::SameLine(0.f, spacing);
		drawChannels();
	} else {
		drawChannels();
		ImGui::SameLine(0.f, spacing);
		drawSwatch();
	}
	return changed;
}

static void showSlotTooltip(const char *text) {
	const auto *viewport = ImGui::GetMainViewport();
	const ImVec2 mouse = ImGui::GetMousePos();
	const float width = ImGui::CalcTextSize(text).x + 2.f * ImGui::GetStyle().WindowPadding.x;
	const float left = viewport->WorkPos.x;
	const float right = left + viewport->WorkSize.x;
	const float x = std::max(left, std::min(mouse.x - width * .5f, right - width));
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(ImVec2(x, mouse.y - ImGui::GetTextLineHeight()), ImGuiCond_Always, ImVec2(0.f, 1.f));
	ImGui::SetTooltip("%s", text);
}

static constexpr char remixSlotPayload[] = "RUI_REMIX_SLOT";

struct RemixSlotPayload {
	ImGuiID server;
	int slot;
};

static void dragRemixSlot(ImGuiID server, int slot) {
	if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip | ImGuiDragDropFlags_PayloadAutoExpire)) {
		const RemixSlotPayload payload{server, slot};
		ImGui::SetDragDropPayload(remixSlotPayload, &payload, sizeof(payload));
		ImGui::EndDragDropSource();
	}
}

static std::vector<size_t> balancedColumnStarts(const std::vector<int> &heights, size_t columns) {
	if (columns <= 1) return {};
	int total = 0, tallest = 0;
	for (int height : heights) {
		total += height;
		tallest = std::max(tallest, height);
	}

	// Find the smallest height that can fit every group in server order.
	// Filling each column up to the limit uses the fewest possible columns.
	int limit = tallest, upper = total;
	while (limit < upper) {
		const int trial = limit + (upper - limit) / 2;
		size_t used = 1;
		int height = 0;
		for (int group : heights) {
			if (height + group > trial) {
				++used;
				height = 0;
			}
			height += group;
		}
		if (used > columns) limit = trial + 1;
		else upper = trial;
	}

	// Pack backwards to find the earliest feasible start of each later column.
	std::vector<size_t> starts(columns - 1);
	size_t end = heights.size();
	for (size_t column = columns - 1; column > 0; --column) {
		int height = 0;
		while (end > column && height + heights[end - 1] <= limit)
			height += heights[--end];
		starts[column - 1] = end;
	}

	// Where several breaks fit, aim for equal heights and reserve one group
	// for each remaining column.
	size_t first = 0;
	for (size_t &start : starts) {
		const double target = static_cast<double>(total) / columns;
		int height = 0;
		size_t next = first;
		while (next <= heights.size() - columns) {
			const int combined = height + heights[next];
			if (combined > limit) break;
			if (next > first && next >= start && std::abs(height - target) <= std::abs(combined - target)) break;
			height = combined;
			++next;
		}
		start = first = next;
		total -= height;
		--columns;
	}
	return starts;
}

void ofApp::drawParameterPanel() {
	const ImGuiViewport *viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowViewport(viewport->ID);
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.f);
	const bool windowVisible = ImGui::Begin("Parameters", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking);
	ImGui::PopStyleVar();
	if (!windowVisible) {
		finishRemix();
		ImGui::End();
		return;
	}
	const float topScale = parameterFontScale(rowHeight);
	const float topFontSize = ImGui::GetStyle().FontSizeBase * topScale;
	const float statsFontSize = topFontSize * 0.9f;
	ImGui::PushFont(nullptr, topFontSize);
	const float sectionGap = 10.f * topScale;
	ImGui::PushFont(nullptr, statsFontSize);
	const float statsWidth = std::ceil(ImGui::CalcTextSize("999 params (999 modif)").x + 2.f * ImGui::GetStyle().WindowPadding.x);
	const float statsReadoutHeight = 2.f * ImGui::GetTextLineHeight();
	ImGui::PopFont();
	const float topSectionWidth = std::max(1.f, (ImGui::GetContentRegionAvail().x - statsWidth - 2.f * sectionGap) * .5f);
	const float titleRowHeight = ImGui::GetTextLineHeightWithSpacing();
	const float topSectionHeight = titleRowHeight +
		std::max(ImGui::GetFrameHeight(), statsReadoutHeight) + 2.f * ImGui::GetStyle().WindowPadding.y;
	const float topBodyHeight = topSectionHeight - titleRowHeight - ImGui::GetStyle().WindowPadding.y - 1.f;
	const float topFramePaddingY = std::clamp((topBodyHeight - ImGui::GetTextLineHeight()) * .5f, 0.f, ImGui::GetStyle().FramePadding.y);
	ImGui::PushStyleVarY(ImGuiStyleVar_FramePadding, topFramePaddingY);
	ImGui::BeginChild("preset-controls", ImVec2(topSectionWidth, topSectionHeight), ImGuiChildFlags_AlwaysUseWindowPadding);
	ImGui::TextUnformatted("Global Presets");
	const float presetButtonWidths = ImGui::CalcTextSize("+").x + ImGui::CalcTextSize("-").x + 4.f * ImGui::GetStyle().FramePadding.x;
	ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - presetButtonWidths - 2.f * ImGui::GetStyle().ItemSpacing.x));
	ImGui::SetNextWindowSizeConstraints(ImVec2(0.f, 0.f), ImVec2(FLT_MAX, viewport->WorkSize.y * (2.f / 3.f)));
	if (ImGui::BeginCombo("##preset", selectedPreset.empty() ? "No preset" : selectedPreset.c_str(), ImGuiComboFlags_HeightLargest)) {
		for (const auto &preset : client.getPresetsList()) if (preset != OFXREMOTEUI_NO_PRESETS && preset.find('/') == std::string::npos && ImGui::Selectable(preset.c_str(), selectedPreset == preset)) applyPreset(preset);
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	if (!client.isReadyToSend()) ImGui::BeginDisabled();
	if (ImGui::Button("+##global")) { presetNameBuffer[0] = '\0'; ImGui::OpenPopup("save-global-preset"); }
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Save current values as a new global preset");
	if (ImGui::BeginPopup("save-global-preset")) {
		ImGui::TextUnformatted("Save global preset");
		ImGui::SetNextItemWidth(presetNameInputWidth() * topScale);
		if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
		const bool submit = ImGui::InputText("##global-preset-name", presetNameBuffer, sizeof(presetNameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
		if ((ImGui::Button("Save") || submit) && presetNameBuffer[0]) { client.savePresetWithName(presetNameBuffer); ImGui::CloseCurrentPopup(); }
		ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	if (selectedPreset.empty()) ImGui::BeginDisabled();
	if (ImGui::Button("-##global")) client.deletePreset(selectedPreset);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Delete the selected global preset");
	if (selectedPreset.empty()) ImGui::EndDisabled();
	if (!client.isReadyToSend()) ImGui::EndDisabled();
	ImGui::EndChild();
	ImGui::SameLine(0.f, sectionGap);
	ImGui::BeginChild("group-filter-controls", ImVec2(topSectionWidth, topSectionHeight), ImGuiChildFlags_AlwaysUseWindowPadding);
	ImGui::TextUnformatted("Filter Parameters");
	const auto &style = ImGui::GetStyle();
	const float clearWidth = ImGui::CalcTextSize("Clear").x + style.FramePadding.x * 2.f;
	const char *descriptionLabel = "Desc.";
	const float checkboxWidth = ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(descriptionLabel).x;
	ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - clearWidth - checkboxWidth - style.ItemSpacing.x * 2.f));
	// ImGui maps Cmd to ImGuiMod_Ctrl on macOS.
	ImGui::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_F, ImGuiInputFlags_RouteGlobal);
	ImGui::InputTextWithHint("##filter", "type here...", filterBuffer, sizeof(filterBuffer));
	ImGui::SameLine();
	ImGui::Checkbox(descriptionLabel, &searchParameterDescriptions);
	ImGui::SetItemTooltip("Include parameter descriptions in the search");
	ImGui::SameLine();
	if (ImGui::Button("Clear")) filterBuffer[0] = '\0';
	ImGui::EndChild();
	ImGui::PopStyleVar();
	ImGui::PopFont();
	if (highlightChangesSinceLoad && !changedSinceLoad.empty())
		changedHighlightPulse = .5f + .5f * std::sin(static_cast<float>(glfwGetTime()) * 2.f * 3.14159265f);
	const auto server = bindingServer();
	auto &collapsedGroups = collapsedGroupsByServer[server];
	const auto serverTimelines = floatTimelines.find(server);
	const float groupAnimationNow = static_cast<float>(glfwGetTime());
	for (auto it = groupToggleTimes.begin(); it != groupToggleTimes.end();) {
		if (groupAnimationNow - it->second >= groupAnimationDuration) it = groupToggleTimes.erase(it);
		else ++it;
	}
	// Keep parameter references valid through the list draw. Widgets edit local
	// values and send a copy only when they change.
	std::unique_lock parameterLock(client.getDataMutex());
	const auto names = client.isReadyToSend() ? client.getAllParamNamesList() : std::vector<std::string>{};
	parameterSearch.setQuery(filterBuffer, names.size());
	const bool filtering = !parameterSearch.empty();
	std::vector<const RemoteUIParam *> parameters;
	parameters.reserve(names.size());
	for (const auto &name : names) parameters.push_back(&client.getParamRefForName(name));

	std::unordered_set<std::string> matchingGroups, matchingHeaders;
	std::vector<bool> matchingRows(filtering ? names.size() : 0);
	if (filtering) {
		for (size_t i = 0; i < names.size(); ++i) {
			const auto &p = *parameters[i];
			if (p.type == REMOTEUI_PARAM_SPACER && parameterSearch.matches(p.stringVal)) {
				matchingHeaders.insert(p.group);
			} else if (p.type != REMOTEUI_PARAM_SPACER &&
				(parameterSearch.matches(names[i]) || (searchParameterDescriptions && parameterSearch.matches(p.description)))) {
				matchingGroups.insert(p.group);
				matchingRows[i] = true;
			}
		}
	}
	size_t paramCount = 0;
	std::vector<size_t> visible;
	visible.reserve(names.size());
	for (size_t i = 0; i < names.size(); ++i) {
		const auto &p = *parameters[i];
		if (p.type != REMOTEUI_PARAM_SPACER) ++paramCount;
		if (p.type == REMOTEUI_PARAM_SPACER) {
			if (!filtering || matchingHeaders.count(p.group) || matchingGroups.count(p.group)) visible.push_back(i);
		} else if (filtering) {
			if (matchingRows[i] || matchingHeaders.count(p.group)) visible.push_back(i);
		} else if (!collapsedGroups.count(p.group) || groupToggleTimes.count(p.group)) visible.push_back(i);
	}
	const float footerScale = topScale;
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * footerScale);
	ImGui::SameLine(0.f, sectionGap);
	ImGui::BeginChild("client-status", ImVec2(statsWidth, topSectionHeight), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
	ImGui::TextUnformatted("Stats");
	ImGui::SetItemTooltip("An orange dot means the window is redrawing continuously");
	ImGui::SameLine(0.f, std::round(4.f * topScale));
	const float dotSize = 2.f * std::max(2.f, std::round(2.5f * topScale));
	const float titleHeight = ImGui::GetTextLineHeight();
	const ImVec2 dotPosition = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(dotSize, titleHeight));
	if (continuousDrawing && ImGui::IsItemVisible()) {
		ImGui::GetWindowDrawList()->AddCircleFilled({dotPosition.x + dotSize * .5f, dotPosition.y + titleHeight * .5f},
			dotSize * .5f, IM_COL32(255, 150, 0, 128));
	}
	ImGui::PushFont(nullptr, statsFontSize);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.f));
	ImVec4 statusTextColor = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	statusTextColor.w *= .6f;
	ImGui::PushStyleColor(ImGuiCol_Text, statusTextColor);
	const std::string total = ofToString(paramCount) + " params";
	const std::string modified = ofToString(changedSinceLoad.size()) + " modif";
	const std::string counts = total + " (" + modified + ")";
	const bool splitCounts = ImGui::CalcTextSize(counts.c_str()).x > ImGui::GetContentRegionAvail().x;
	const float readoutHeight = ImGui::GetTextLineHeight() * (splitCounts ? 3.f : 2.f);
	if (readoutHeight > topBodyHeight) {
		ImGui::PopFont();
		ImGui::PushFont(nullptr, statsFontSize * std::max(.5f, topBodyHeight / readoutHeight));
	}
	if (!splitCounts) {
		ImGui::TextUnformatted(counts.c_str());
	} else {
		ImGui::TextUnformatted(total.c_str());
		ImGui::TextUnformatted(modified.c_str());
	}
	ImGui::Text("fps: %.0f", frameRate);
	ImGui::PopStyleColor();
	ImGui::PopStyleVar();
	ImGui::PopFont();
	ImGui::EndChild();

	const float footerSpacing = ImGui::GetStyle().ItemSpacing.x;
	auto footerButtonWidth = [](const char *label) { return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.f; };
	const float hostWidth = std::floor(90.f * footerScale);
	const float portWidth = std::floor(60.f * footerScale);
	const float hostPortGap = 10.f * footerScale;
	const bool syncingParams = client.isReadyToSend() && (client.isSyncingParameters() || !receivedFullSync);
	const std::string pendingText = pendingPresetFiles.empty() ? "" : ofToString(pendingPresetFiles.size()) + " preset file(s) waiting for sync";
	const auto neighbors = client.getNeighbors();
	const std::string serverLabel = "Server(" + ofToString(neighbors.size()) + "):";
	constexpr auto serverPlaceholder = "Select server";
	std::string serverPreview = serverPlaceholder;
	if (client.isReadyToSend()) {
		std::string connectedServer = host + ":" + ofToString(port);
		for (const auto &neighbor : neighbors) {
			if (neighbor.IP == host && neighbor.port == port) {
				if (!neighbor.binary.empty()) connectedServer = neighbor.binary;
				else if (!neighbor.name.empty()) connectedServer = neighbor.name;
				break;
			}
		}
		serverPreview = std::move(connectedServer);
	}
	const float dividerWidth = 12.f * footerScale;
	const float syncContinuousGap = 10.f * footerScale;
	const float connectButtonWidth = std::max(footerButtonWidth("Connect"), footerButtonWidth("Disconnect"));
	const float nonStopLabelWidth = ImGui::CalcTextSize("Non-Stop").x;
	const float syncControlsWidth = dividerWidth + footerSpacing + footerButtonWidth("Sync") + syncContinuousGap + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + nonStopLabelWidth;
	const float connectionRowWidth = ImGui::CalcTextSize("Host:").x + hostWidth + hostPortGap +
		ImGui::CalcTextSize("Port:").x + portWidth + ImGui::GetFrameHeight() + connectButtonWidth + 5.f * footerSpacing;
	const float serverLabelWidth = ImGui::CalcTextSize(serverLabel.c_str()).x + footerSpacing;
	const float slotGap = std::round(3.f * footerScale);
	const float cellSize = (ImGui::GetTextLineHeight() + ImGui::GetFrameHeight()) * .5f;
	const float slotWidth = slotCount * cellSize + (slotCount - 1) * slotGap;
	const float minDropdownWidth = ImGui::GetFrameHeight() + footerButtonWidth(serverPlaceholder);
	const float controlsWidth = std::max(connectionRowWidth, serverLabelWidth + minDropdownWidth + footerSpacing + syncControlsWidth);
	const float serverDropdownWidth = std::floor(controlsWidth - serverLabelWidth - footerSpacing - syncControlsWidth);

	const float helpWidth = ImGui::CalcTextSize("(?)").x + ImGui::GetStyle().ItemInnerSpacing.x;
	const float slotPanelWidth = std::ceil(helpWidth + slotWidth + 2.f * style.WindowPadding.x);
	minimumWindowWidth = static_cast<int>(std::ceil(controlsWidth + 4.f * style.WindowPadding.x + sectionGap + slotPanelWidth));
	const float rowStep = ImGui::GetFrameHeightWithSpacing() + std::round(6.f * footerScale);
	const float slotTop = std::round((ImGui::GetFrameHeight() - cellSize) * .5f);
	const float footerHeight = 2.f * ImGui::GetStyle().WindowPadding.y + rowStep + ImGui::GetFrameHeight();
	ImGui::PopFont();

	
	const float parameterListGap = 6.f;
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + parameterListGap);
	ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0.f, 0.f, 0.f, 0.f));
	if (ImGui::BeginChild("param-list", ImVec2(0, -footerHeight - ImGui::GetStyle().ItemSpacing.y - parameterListGap), ImGuiChildFlags_AlwaysUseWindowPadding)) {
		if (!client.isReadyToSend()) {
			ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * topScale);
			ImGui::TextDisabled("Connect to an ofxRemoteUI Server to edit its parameters.");
			ImGui::PopFont();
		} else if (!receivedFullSync && names.empty()) {
			ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * topScale);
			ImGui::TextDisabled("Waiting for server parameter data...");
			ImGui::PopFont();
		} else if (names.empty()) {
			ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * topScale);
			ImGui::TextDisabled("Sync completed with no parameters. Check the server and try Sync.");
			ImGui::PopFont();
		}
		if (!pendingText.empty()) ImGui::TextDisabled("%s", pendingText.c_str());
		ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 2.0f);
		std::vector<size_t> blockStarts;
		for (size_t row = 0; row < visible.size(); ++row) {
			if (row == 0 || parameters[visible[row]]->type == REMOTEUI_PARAM_SPACER) blockStarts.push_back(row);
		}
		const size_t blockCount = blockStarts.size();
		blockStarts.push_back(visible.size());
		// Keep each group intact and give its header, preset controls and slider
		// enough room before adding another column. Larger parameter text needs
		// proportionally more space, while the fixed group controls set a minimum.
		const float defaultRowHeight = ImGui::GetFontSize() / .8f + 2.f;
		const float effectiveRowHeight = rowHeight > 0.f ? rowHeight : defaultRowHeight;
		const float minimumColumnWidth = 160.f + (columnBaseWidth - 160.f) * effectiveRowHeight / defaultRowHeight;
		const int columnCount = std::max(1, std::min(static_cast<int>(blockCount), static_cast<int>(ImGui::GetContentRegionAvail().x / minimumColumnWidth)));
		constexpr float groupBottomPadding = 4.f;
		std::vector<size_t> columnStarts;
		if (columnCount > 1) {
			const float parameterRowHeight = ImGui::GetFrameHeightWithSpacing();
			std::vector<int> heights;
			heights.reserve(blockCount);
			for (size_t i = 0; i < blockCount; ++i) {
				const size_t rows = blockStarts[i + 1] - blockStarts[i];
				const bool headerOnly = rows == 1 && parameters[visible[blockStarts[i]]]->type == REMOTEUI_PARAM_SPACER;
				const float padding = headerOnly ? 0.f : groupBottomPadding + style.ItemSpacing.y;
				heights.push_back(static_cast<int>(std::round(rows * parameterRowHeight + padding + style.ItemSpacing.y)));
			}
			columnStarts = balancedColumnStarts(heights, columnCount);
			ImGui::Columns(columnCount, "parameter-columns", false);
		}
		ImDrawList *drawList = ImGui::GetWindowDrawList();
		const float parameterIndent = ImGui::GetStyle().IndentSpacing * .5f;
		size_t nextColumn = 0;
		ImDrawListSplitter background;
		for (size_t i = 0; i < blockCount; ++i) {
			if (nextColumn < columnStarts.size() && i == columnStarts[nextColumn]) { ImGui::NextColumn(); ++nextColumn; }
			background.Split(drawList, 2);
			background.SetCurrentChannel(drawList, 1);
			const float groupRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
			ImGui::BeginGroup();
			ImGui::PushID(static_cast<int>(i));
			const size_t blockStart = blockStarts[i];
			const size_t blockSize = blockStarts[i + 1] - blockStart;
			const size_t firstIndex = visible[blockStart];
			const auto &firstParam = *parameters[firstIndex];
			const bool hasHeader = firstParam.type == REMOTEUI_PARAM_SPACER;
			if (hasHeader) {
				ImGui::PushID(0);
				ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 1.f, 1.f, 1.f));
				drawGroupHeader(names[firstIndex], firstParam, collapsedGroups);
				ImGui::PopStyleColor();
				ImGui::PopID();
			}
			const size_t firstRow = hasHeader ? 1 : 0;
			const bool hasContent = firstRow < blockSize;
			const std::string &group = firstParam.group;
			const bool collapsing = collapsedGroups.count(group) != 0;
			const auto animation = groupToggleTimes.find(group);
			const bool animating = !filtering && hasContent && animation != groupToggleTimes.end();
			bool drawContent = hasContent;
			bool animationChild = false;
			if (animating) {
				const float progress = std::clamp((groupAnimationNow - animation->second) / groupAnimationDuration, 0.f, 1.f);
				constexpr float curveStrength = 1.25f;
				const float eased = .5f + .5f * std::tanh((2.f * progress - 1.f) * curveStrength) / std::tanh(curveStrength);
				const float fraction = collapsing ? 1.f - eased : eased;
				const auto height = groupContentHeights.find(group);
				const float rowSpacing = ImGui::GetStyle().ItemSpacing.y;
				const float estimatedHeight = groupBottomPadding + (blockSize - firstRow) * (ImGui::GetFrameHeight() + rowSpacing);
				const float fullHeight = height != groupContentHeights.end() ? height->second : estimatedHeight;
				const float animatedHeight = std::floor(fullHeight * fraction);
				// ImGui clamps child windows to four pixels. Keep moving through the last pixels.
				animationChild = animatedHeight >= 4.f;
				if (animationChild) {
					drawContent = ImGui::BeginChild("group-animation", ImVec2(0.f, animatedHeight), ImGuiChildFlags_None,
						ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
				} else {
					drawContent = false;
					if (animatedHeight > 0.f) ImGui::Dummy(ImVec2(0.f, animatedHeight));
				}
			}
			if (drawContent) {
				const float contentStartY = ImGui::GetCursorPosY();
				if (parameterIndent > 0.f) ImGui::Indent(parameterIndent);
				auto *columns = ImGui::GetCurrentWindow()->DC.CurrentColumns;
				const float columnStart = columns ? columns->LineMinY : 0.f;
				ImGuiListClipper clipper;
				clipper.Begin(static_cast<int>(blockSize - firstRow));
				while (clipper.Step()) {
					for (int offset = clipper.DisplayStart; offset < clipper.DisplayEnd; ++offset) {
						const size_t row = firstRow + offset;
						const size_t index = visible[blockStart + row];
						ImGui::PushID(static_cast<int>(row));
						if (continuousRefresh) ImGui::BeginDisabled();
						if (animating) ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
						const auto &name = names[index];
						const auto &param = *parameters[index];
						const FloatTimeline *timeline = nullptr;
						if (param.type == REMOTEUI_PARAM_FLOAT && serverTimelines != floatTimelines.end()) {
							const auto curve = serverTimelines->second.find(name);
							if (curve != serverTimelines->second.end()) timeline = &curve->second;
						}
						drawParameter(name, param, timeline);
						if (animating) ImGui::PopItemFlag();
						if (continuousRefresh) ImGui::EndDisabled();
						ImGui::PopID();
					}
				}
				// The clipper advances LineMinY when it skips rows. NextColumn
				// still needs the original start to align neighboring columns.
				if (columns) columns->LineMinY = columnStart;
				if (parameterIndent > 0.f) ImGui::Unindent(parameterIndent);
				ImGui::Dummy(ImVec2(0.f, groupBottomPadding));
				// EndChild adds the trailing item spacing when it advances the parent cursor.
				const float measuredHeight = ImGui::GetCursorPosY() - contentStartY - ImGui::GetStyle().ItemSpacing.y;
				if (!filtering && measuredHeight > groupBottomPadding) groupContentHeights[group] = measuredHeight;
			}
			if (animationChild) ImGui::EndChild();
			ImGui::PopID();
			ImGui::EndGroup();
			const ImVec2 min = ImGui::GetItemRectMin(), measuredMax = ImGui::GetItemRectMax();
			const ImVec2 max(groupRight, measuredMax.y);
			background.SetCurrentChannel(drawList, 0);
			// Tint the underlying window with the group hue.
			const ImU32 groupFill = firstParam.a
				? IM_COL32(firstParam.r, firstParam.g, firstParam.b, 46)
				: ImGui::GetColorU32(ImGuiCol_ChildBg);
			if (ImGui::IsRectVisible(min, max)) drawList->AddRectFilled(min, max, groupFill, 5.f);
			background.Merge(drawList);
			ImGui::Spacing();
		}
		if (columnCount > 1) ImGui::Columns(1);
		ImGui::PopStyleVar();
	}
	ImGui::EndChild();
	ImGui::PopStyleColor();
	parameterLock.unlock();
	drawTimelineDeleteConfirmation();
	if (bindingPopupRequested) {
		const ImGuiViewport *viewport = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * .5f,
			viewport->WorkPos.y + viewport->WorkSize.y * .5f), ImGuiCond_Appearing, ImVec2(.5f, .5f));
		ImGui::OpenPopup("Param <-> Controller Binding...");
		bindingPopupRequested = false;
		bindingPopupActive = true;
	}
	if (bindingPopupActive) {
		const bool listeningForBinding = controllers.learning.has_value();
		const ImVec4 popupBg = ImGui::GetStyle().Colors[ImGuiCol_PopupBg];
		if (listeningForBinding) {
			const float pulse = .5f + .5f * std::sin(static_cast<float>(glfwGetTime()) * 2.f * 3.14159265f);
			const float redBlend = .15f * pulse;
			ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(
				popupBg.x * (1.f - redBlend) + redBlend,
				popupBg.y * (1.f - redBlend),
				popupBg.z * (1.f - redBlend),
				popupBg.w));
		}
		if (ImGui::BeginPopupModal("Param <-> Controller Binding...", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			if (!controllers.learning) {
				ImGui::CloseCurrentPopup();
				bindingPopupActive = false;
			} else {
				ImGui::Text("Waiting for controller input to connect to: \"%s\"", controllers.learning->name.c_str());
				ImGui::Dummy(ImVec2(0.f, ImGui::GetTextLineHeight() * .2f));
				ImGui::Separator();
				ImGui::Dummy(ImVec2(0.f, ImGui::GetTextLineHeight() * .2f));
				if (controllers.learning->remixFader)
					ImGui::TextUnformatted("Move a MIDI knob, fader or joystick axis\nto control the Remix fader.");
				else ImGui::TextUnformatted("Move/Press any MIDI or joystick control\nto bind it to this parameter.");
				ImGui::Dummy(ImVec2(0.f, ImGui::GetTextLineHeight() * .5f));
				const float cancelWidth = ImGui::CalcTextSize("Cancel Bind").x + ImGui::GetStyle().FramePadding.x * 2.f;
				ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - cancelWidth));
				const bool cancelClicked = ImGui::Button("Cancel Bind");
				if (cancelClicked || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
					controllers.learning.reset();
					bindingPopupActive = false;
					ImGui::CloseCurrentPopup();
				}
			}
			ImGui::EndPopup();
		} else {
			controllers.learning.reset();
			bindingPopupActive = false;
		}
		if (listeningForBinding) ImGui::PopStyleColor();
	}
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + parameterListGap);
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * footerScale);
	const float connectionPanelWidth = std::max(1.f, ImGui::GetContentRegionAvail().x - sectionGap - slotPanelWidth);
	ImGui::BeginChild("connection-controls", ImVec2(connectionPanelWidth, footerHeight), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
	const ImVec2 origin = ImGui::GetCursorPos();
	const float controlsX = origin.x + std::max(0.f, std::floor((ImGui::GetContentRegionAvail().x - controlsWidth) * .5f));
	ImGui::SetCursorPosX(controlsX);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Host:");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(hostWidth);
	ImGui::InputTextWithHint("##host", "Host / IP", hostBuffer, sizeof(hostBuffer));
	ImGui::SameLine(0.f, footerSpacing + hostPortGap);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Port:");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(portWidth);
	ImGui::InputInt("##port", &portBuffer, 0, 0);
	ImGui::SameLine();
	ImGui::Dummy(ImVec2(ImGui::GetFrameHeight(), ImGui::GetFrameHeight()));
	const ImVec2 indicatorMin = ImGui::GetItemRectMin(), indicatorMax = ImGui::GetItemRectMax();
	const ImVec2 indicatorCenter((indicatorMin.x + indicatorMax.x) * .5f, (indicatorMin.y + indicatorMax.y) * .5f);
	const bool connected = client.isReadyToSend();
	const bool connecting = status == "Connecting…" || syncingParams;
	const ImU32 statusColor = connecting ? IM_COL32(240, 190, 45, 255) :
		(connected ? IM_COL32(75, 210, 100, 255) : IM_COL32(145, 145, 145, 255));
	ImDrawList *indicatorDrawList = ImGui::GetWindowDrawList();
	const float indicatorRadius = ImGui::GetFrameHeight() * .25f;
	indicatorDrawList->AddCircleFilled(indicatorCenter, indicatorRadius,
		ImGui::GetColorU32(statusColor, connected && !connecting ? .85f : .40f));
	const int syncTotal = client.getSyncTotalCount();
	if (connecting) {
		const float fraction = syncingParams && client.isSyncingParameters() && syncTotal > 0
			? std::clamp(static_cast<float>(client.getSyncReceivedCount()) / syncTotal, 0.f, 1.f)
			: 0.f;
		const ImU32 indicatorColor = ImGui::GetColorU32(statusColor);
		if (fraction >= 1.f) {
			indicatorDrawList->AddCircleFilled(indicatorCenter, indicatorRadius, indicatorColor);
		} else if (fraction > 0.f) {
			constexpr float pi = 3.14159265358979323846f;
			indicatorDrawList->PathLineTo(indicatorCenter);
			indicatorDrawList->PathArcTo(indicatorCenter, indicatorRadius, -pi * .5f, -pi * .5f + 2.f * pi * fraction);
			indicatorDrawList->PathFillConcave(indicatorColor);
		}
	}
	if (ImGui::IsItemHovered()) {
		ImGui::BeginTooltip();
		ImGui::TextUnformatted(status.c_str());
		ImGui::EndTooltip();
	}
	ImGui::SameLine();
	if (ImGui::Button(connected ? "Disconnect" : "Connect", ImVec2(connectButtonWidth, 0))) {
		if (connected) disconnectFromServer();
		else connectTo(hostBuffer, portBuffer);
	}
	ImGui::SetCursorPos(ImVec2(controlsX, origin.y + rowStep));
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(serverLabel.c_str());
	ImGui::SameLine();
	ImGui::SetNextItemWidth(serverDropdownWidth);
	const bool serverDropdownOpen = ImGui::BeginCombo("##servers", serverPreview.c_str());
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
			ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
			ImGui::SetTooltip("Connect ofxRemoteUIServers running on this LAN");
		}
	if (serverDropdownOpen) {
		if (neighbors.empty()) ImGui::TextDisabled("No servers discovered yet");
		for (size_t i = 0; i < neighbors.size(); ++i) {
			const auto &neighbor = neighbors[i];
			std::string label = neighbor.binary.empty() ? "Server" : neighbor.binary;
			if (!neighbor.name.empty()) label += " on \"" + neighbor.name + "\"";
			label += " @ " + neighbor.IP + ":" + ofToString(neighbor.port);
			const bool selected = client.isReadyToSend() && neighbor.IP == host && neighbor.port == port;
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(label.c_str(), selected) && !selected) connectTo(neighbor.IP, neighbor.port);
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	ImGui::Dummy(ImVec2(dividerWidth, ImGui::GetFrameHeight()));
	const ImVec2 dividerMin = ImGui::GetItemRectMin(), dividerMax = ImGui::GetItemRectMax();
	const float dividerX = (dividerMin.x + dividerMax.x) * .5f;
	ImGui::GetWindowDrawList()->AddLine(ImVec2(dividerX, dividerMin.y + ImGui::GetFrameHeight() * .1f),
		ImVec2(dividerX, dividerMax.y - ImGui::GetFrameHeight() * .1f), ImGui::GetColorU32(ImGuiCol_Separator));
	ImGui::SameLine(); if (ImGui::Button("Sync") && client.isReadyToSend()) client.requestCompleteUpdate();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		ImGui::SetTooltip("Pulls the Current Param values from the server");
	}
	ImGui::SameLine(0.f, syncContinuousGap); ImGui::Checkbox("Non-Stop", &continuousRefresh);

	ImGui::EndChild();
	ImGui::SameLine(0.f, sectionGap);
	ImGui::BeginChild("slot-controls", ImVec2(slotPanelWidth, footerHeight), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
	const ImVec2 slotOrigin = ImGui::GetCursorPos();
	const float slotX = slotOrigin.x + helpWidth;
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
		showSlotTooltip("Temporary Save Slots\nClick an empty slot to capture all current parameter values.\n"
			"Click a numbered slot to restore it. Right-click to update it, copy its values or delete it.\n"
			"Drag a numbered slot into a mixer input or right-click and choose Send to Mixer.\n"
			"Seven slots per server IP and port. Saved automatically when you quit.");
	}
	ImGui::SetCursorPos(ImVec2(slotX, slotOrigin.y + slotTop));
	const ImVec2 slotsTop = ImGui::GetCursorScreenPos();
	drawSlots(cellSize, slotGap, paramCount);
	ImGui::SetCursorPos(ImVec2(slotX, slotOrigin.y + rowStep));
	drawRemixMixer(slotsTop, cellSize, slotGap, slotWidth);
	ImGui::EndChild();
	ImGui::PopFont();
	ImGui::End();
}

void ofApp::drawSlots(float cellSize, float gap, size_t paramCount) {
	const ImVec2 origin = ImGui::GetCursorPos();
	const bool ready = client.isReadyToSend() && receivedFullSync && !client.isSyncingParameters() && !presetReplyPending;
	const bool canCapture = ready && paramCount > 0 && !remixDrag;
	const auto server = slotServer();
	const ImGuiID serverId = ImGui::GetID(server.c_str());
	auto &slots = slotsByServer[server];
	ImGui::PushID(server.c_str());
	for (int i = 0; i < slotCount; ++i) {
		ImGui::PushID(i);
		const float x = origin.x + i * (cellSize + gap);
		ImGui::SetCursorPos(ImVec2(x, origin.y));
		const bool filled = !slots[i].params.empty();
		const bool enabled = filled ? ready && !continuousRefresh : canCapture;
		const bool canDragToMixer = filled && !remixDrag;
		const float fontSize = ImGui::GetStyle().FontSizeBase * parameterFontScale(rowHeight);
		const bool clicked = ofxRemoteUIImGuiStyle::drawSlotButton(filled ? ofToString(i + 1).c_str() : "##empty",
			ImVec2(cellSize, cellSize), fontSize, filled, enabled || canDragToMixer);
		if (canDragToMixer) dragRemixSlot(serverId, i);
		if (clicked && enabled) useSlot(i);

		// Local slot actions are available even when recall is disabled.
		if (filled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
			ImGui::OpenPopup("slot-menu");
		if (filled && ImGui::BeginPopup("slot-menu")) {
			if (ImGui::MenuItem("Send to Mixer", nullptr, false, !remixDrag && remixLeft != i && remixRight != i))
				assignRemixSlot(i, remixLeft >= 0);
			if (ImGui::MenuItem("Copy all parameters as text")) ImGui::SetClipboardText(slots[i].clipboardText.c_str());
			if (ImGui::MenuItem("Update slot with current state", nullptr, false, canCapture)) captureSlot(i);
			ImGui::Separator();
			if (ImGui::MenuItem("Delete slot")) {
				if (remixLeft == i || remixRight == i) {
					finishRemix();
					assignRemixSlot(-1, remixRight == i);
				}
				slots[i] = {};
				slotsDirty = true;
			}
			ImGui::EndPopup();
		} else if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
			std::string tooltip;
			if (!ready) tooltip = "Connect and sync to use temporary slots";
			else if (filled && continuousRefresh) tooltip = "Turn off Non-Stop to load a slot";
			else if (filled) tooltip = "Load slot " + ofToString(i + 1) + " (" + ofToString(slots[i].params.size()) + " parameters)";
			else tooltip = "Capture all current values in slot " + ofToString(i + 1) + "\nSaved automatically on quit";
			if (canDragToMixer) tooltip += "\nDrag to a mixer slot";
			if (filled) tooltip += "\nRight-click for slot actions";
			showSlotTooltip(tooltip.c_str());
		}
		ImGui::PopID();
	}
	ImGui::PopID();
}

void ofApp::drawRemixMixer(ImVec2 slotsTop, float cellSize, float gap, float width) {
	const auto server = slotServer();
	const auto &slots = slotsByServer.at(server);
	const ImGuiID serverId = ImGui::GetID(server.c_str());
	const auto *payload = ImGui::GetDragDropPayload();
	int draggedSlot = -1;
	ImVec2 cableEnd = ImGui::GetIO().MousePos;
	if (payload && payload->IsDataType(remixSlotPayload) && payload->DataSize == sizeof(RemixSlotPayload)) {
		RemixSlotPayload source;
		std::memcpy(&source, payload->Data, sizeof(source));
		if (source.server == serverId && source.slot >= 0 && source.slot < slotCount && !slots[source.slot].params.empty())
			draggedSlot = source.slot;
	}

	const ImVec2 origin = ImGui::GetCursorPos();
	const float inputY = origin.y + std::round((ImGui::GetFrameHeight() - cellSize) * .5f);
	const float fontSize = ImGui::GetStyle().FontSizeBase * parameterFontScale(rowHeight);
	ImGui::PushID("remix-mixer");
	const auto drawInput = [&](bool right, float x, int slot) {
		ImGui::PushID(right);
		ImGui::SetCursorPos(ImVec2(x, inputY));
		const std::string label = slot < 0 ? "###input" : ofToString(slot + 1) + "###input";
		ofxRemoteUIImGuiStyle::drawSlotButton(label.c_str(), ImVec2(cellSize, cellSize), fontSize, slot >= 0, !remixDrag);
		const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
		const ImVec2 input((min.x + max.x) * .5f, min.y);
		if (!remixDrag && draggedSlot >= 0 && ImGui::BeginDragDropTarget()) {
			if (const auto *drop = ImGui::AcceptDragDropPayload(remixSlotPayload,
				ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptDrawAsHovered |
				ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
				cableEnd = input;
				if (drop->IsDelivery()) assignRemixSlot(draggedSlot, right);
			}
			ImGui::EndDragDropTarget();
		}
		if (slot >= 0 && !remixDrag && ImGui::BeginPopupContextItem("input-menu")) {
			if (ImGui::MenuItem("Remove from Mixer")) assignRemixSlot(-1, right);
			ImGui::EndPopup();
		}
		if (slot >= 0) ImGui::SetItemTooltip("Slot %d. Right-click to remove from mixer.", slot + 1);
		else ImGui::SetItemTooltip("Drop a numbered slot here.");
		ImGui::PopID();
		return input;
	};
	const ImVec2 leftInput = drawInput(false, origin.x, remixLeft);
	const ImVec2 rightInput = drawInput(true, origin.x + width - cellSize, remixRight);

	const bool paired = hasRemixPair();
	const bool enabled = paired && canApplySlotValues();
	float percent = 100.f * remixPosition;
	ImGui::SetCursorPos(ImVec2(origin.x + cellSize + gap, origin.y));
	ImGui::SetNextItemWidth(width - 2.f * (cellSize + gap));
	ImGui::BeginDisabled(!enabled);
	ImVec4 grab = ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab);
	ImVec4 activeGrab = enabled ? ImGui::GetStyleColorVec4(ImGuiCol_SliderGrabActive) : grab;
	grab.w *= enabled ? .55f : .35f;
	activeGrab.w *= enabled ? .25f : .35f;
	ImGui::PushStyleColor(ImGuiCol_SliderGrab, grab);
	ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, activeGrab);
	const bool moved = ImGui::SliderFloat("##remix-fader", &percent, 0.f, 100.f, enabled ? "Remix %.1f%%" : "Mixer",
		ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat);
	ImGui::PopStyleColor(2);
	if (moved) remixPosition = percent / 100.f;
	if (enabled && (moved || ImGui::IsItemActivated() || remixDrag)) updateRemix(!ImGui::IsItemActive());
	else if (remixDrag) finishRemix();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
		if (enabled) ImGui::SetTooltip("Crossfade between the left and right slots. Right-click to bind a controller.");
		else if (!paired) ImGui::SetTooltip("Assign two different slots to the mixer.");
		else if (continuousRefresh) ImGui::SetTooltip("Turn off Non-Stop to remix.");
		else ImGui::SetTooltip("Connect and sync to remix.");
	}
	ImGui::EndDisabled();
	if (ImGui::BeginPopupContextItem("remix-controller")) {
		if (ImGui::MenuItem("Bind Controller", nullptr, false, enabled && !remixDrag)) {
			controllers.beginLearn(ControllerBindings::remixTarget());
			bindingPopupRequested = true;
		}
		ImGui::EndPopup();
	}
	ImGui::PopID();
	const auto drawCable = [&](ImDrawList &draw, int slot, ImVec2 end, ImU32 color) {
		const ImVec2 start(slotsTop.x + slot * (cellSize + gap) + cellSize * .5f, slotsTop.y + cellSize);
		const float bend = std::max(cellSize * .5f, (end.y - start.y) * .65f);
		const ImVec2 out(start.x, start.y + bend), in(end.x, end.y - bend);
		const float thickness = cellSize * .12f;
		draw.AddBezierCubic(start, out, in, end, ImGui::GetColorU32(ImGuiCol_WindowBg), thickness * 1.8f);
		draw.AddBezierCubic(start, out, in, end, color, thickness);
	};
	auto &draw = *ImGui::GetWindowDrawList();
	const ImU32 connectedColor = ImGui::GetColorU32(ImVec4(.6f, .6f, .6f, 1.f));
	if (remixLeft >= 0) drawCable(draw, remixLeft, leftInput, connectedColor);
	if (remixRight >= 0) drawCable(draw, remixRight, rightInput, connectedColor);
	if (draggedSlot >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsMousePosValid(&cableEnd)) {
		auto &foreground = *ImGui::GetForegroundDrawList(ImGui::GetWindowViewport());
		drawCable(foreground, draggedSlot, cableEnd, ImGui::GetColorU32(ImGuiCol_CheckMark));
	}
}

void ofApp::drawGroupHeader(const std::string &name, const RemoteUIParam &param,
	std::unordered_set<std::string> &collapsedGroups) {
	ImGui::PushID(name.c_str());
	ImGui::PushFont(gui.getGroupHeaderFont(), ImGui::GetStyle().FontSizeBase * parameterFontScale(rowHeight));
	const auto &style = ImGui::GetStyle();
	const ImVec2 pos = ImGui::GetCursorScreenPos();
	const float width = ImGui::GetContentRegionAvail().x;
	const float height = ImGui::GetFrameHeight();
	if (param.a) ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height), IM_COL32(param.r * 3 / 4, param.g * 3 / 4, param.b * 3 / 4, param.a), 5.f);
	const std::string &group = param.group;
	const float controlsWidth = std::min(185.f, std::max(100.f, width * .52f));
	const float titleWidth = std::max(1.f, width - controlsWidth - ImGui::GetStyle().ItemSpacing.x);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.f, 0.f, 0.f, 0.f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.f, 1.f, 1.f, .16f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.f, 1.f, 1.f, .24f));
	const bool filtering = filterBuffer[0] != '\0';
	if (ImGui::Button("##toggle-group", ImVec2(titleWidth, height)) && !filtering) {
		if (collapsedGroups.count(group)) collapsedGroups.erase(group); else collapsedGroups.insert(group);
		groupToggleTimes[group] = static_cast<float>(glfwGetTime());
		saveCollapsedGroups();
	}
	if (ImGui::BeginPopupContextItem("group-context")) {
		std::vector<std::pair<std::string, RemoteUIParam>> restoredParams;
		for (const auto &paramName : client.getAllParamNamesList()) {
			const auto &current = client.getParamRefForName(paramName);
			const auto baseline = changeBaseline.find(paramName);
			if (current.group != group || current.type == REMOTEUI_PARAM_SPACER ||
				baseline == changeBaseline.end() || current.type != baseline->second.type ||
				sameParameterValue(current, baseline->second)) continue;
			auto restored = current;
			if (copyParameterValue(restored, baseline->second)) restoredParams.emplace_back(paramName, std::move(restored));
		}
		if (ImGui::MenuItem("Restore group parameter values", nullptr, false,
			client.isReadyToSend() && !continuousRefresh && !restoredParams.empty())) {
			for (const auto &[paramName, restored] : restoredParams) sendEditedParam(paramName, restored);
			appendLog("Restored baseline values for group \"" + group + "\" (" + ofToString(restoredParams.size()) + " parameters)");
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
			ImGui::SetTooltip("Restores all parameters in this group to their values from the first sync or last acknowledged save.");
		if (ImGui::MenuItem("Copy parameter group name")) ImGui::SetClipboardText(group.c_str());
		ImGui::EndPopup();
	}
	const float fontSize = ImGui::GetFontSize();
	const float arrowSize = fontSize * .70f;
	const float arrowX = pos.x + style.FramePadding.x, arrowY = pos.y + (height - arrowSize) * .5f;
	const float titleX = arrowX + arrowSize + style.ItemInnerSpacing.x;
	ImDrawList *headerDrawList = ImGui::GetWindowDrawList();
	headerDrawList->PushClipRect(pos, ImVec2(pos.x + titleWidth, pos.y + height), true);
	const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);
	if (!filtering && collapsedGroups.count(group)) {
		headerDrawList->AddTriangleFilled(ImVec2(arrowX, arrowY), ImVec2(arrowX + arrowSize, arrowY + arrowSize * .5f), ImVec2(arrowX, arrowY + arrowSize), textColor);
	} else {
		headerDrawList->AddTriangleFilled(ImVec2(arrowX, arrowY), ImVec2(arrowX + arrowSize, arrowY), ImVec2(arrowX + arrowSize * .5f, arrowY + arrowSize), textColor);
	}
	headerDrawList->AddText(ImVec2(titleX, pos.y + style.FramePadding.y), textColor, param.stringVal.c_str());
	headerDrawList->PopClipRect();
	const float titleTextWidth = std::max(0.f, pos.x + titleWidth - titleX);
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) && ImGui::CalcTextSize(param.stringVal.c_str()).x > titleTextWidth) {
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		ImGui::SetTooltip("%s", param.stringVal.c_str());
	}
	ImGui::PopStyleColor(3);
	ImGui::PopFont();
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * parameterFontScale(rowHeight));
	ImGui::SameLine();
	const bool canUseGroup = client.isReadyToSend() && !group.empty();
	const float presetHeight = sliderGrabHeight(ImGui::GetFrameHeight());
	const float presetY = pos.y + (height - presetHeight) * .5f;
	const float presetSignWidth = std::max(ImGui::CalcTextSize("+").x, ImGui::CalcTextSize("-").x) + 2.f * style.FramePadding.x;
	const float presetButtonWidth = std::min(std::max({24.f, fontSize * 1.5f, presetSignWidth}), std::max(1.f, (controlsWidth - 40.f - ImGui::GetStyle().ItemSpacing.x * 2.f) * .5f));
	const float buttonR = param.r / 255.f, buttonG = param.g / 255.f, buttonB = param.b / 255.f;
	auto presetButton = [&](const char *label) {
		ofxRemoteUIImGuiStyle::pushGroupButtonColors(buttonR, buttonG, buttonB);
		const bool pressed = drawControlAtHeight(presetHeight, presetY, [&] { return ImGui::Button(label, ImVec2(presetButtonWidth, presetHeight)); });
		ImGui::PopStyleColor(3);
		return pressed;
	};
	if (!canUseGroup) ImGui::BeginDisabled();
	if (presetButton("+")) { groupPresetNameBuffer[0] = '\0'; ImGui::OpenPopup("save-group-preset"); }
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		ImGui::SetTooltip("Save a preset for %s", group.c_str());
	}
	if (ImGui::BeginPopup("save-group-preset")) {
		ImGui::Text("Save preset for %s", group.c_str());
		ImGui::SetNextItemWidth(presetNameInputWidth());
		if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
		const bool submit = ImGui::InputText("##preset-name", groupPresetNameBuffer, sizeof(groupPresetNameBuffer), ImGuiInputTextFlags_EnterReturnsTrue);
		if ((ImGui::Button("Save") || submit) && groupPresetNameBuffer[0]) {
			client.saveGroupPresetWithName(groupPresetNameBuffer, group);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	auto &selected = groupPresetSelection[group];
	if (selected.empty()) ImGui::BeginDisabled();
	if (presetButton("-")) client.deleteGroupPreset(selected, group);
	if (selected.empty()) ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		ImGui::SetTooltip("Delete selected group preset");
	}
	ImGui::SameLine();
	ImGui::SetNextItemWidth(std::max(1.f, ImGui::GetContentRegionAvail().x - 1.5f * parameterFontScale(rowHeight)));
	const float r = param.r / 255.f, g = param.g / 255.f, b = param.b / 255.f;
	ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(.12f + r * .32f, .12f + g * .32f, .12f + b * .32f, 1.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(.16f + r * .38f, .16f + g * .38f, .16f + b * .38f, 1.f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(.20f + r * .42f, .20f + g * .42f, .20f + b * .42f, 1.f));
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.16f + r * .40f, .16f + g * .40f, .16f + b * .40f, 1.f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.20f + r * .48f, .20f + g * .48f, .20f + b * .48f, 1.f));
	if (drawControlAtHeight(presetHeight, presetY, [&] { return ImGui::BeginCombo("##group-preset", selected.empty() ? "No preset" : selected.c_str()); })) {
		const std::string prefix = group + "/";
		for (const auto &preset : client.getPresetsList()) {
			if (preset.compare(0, prefix.size(), prefix) != 0) continue;
			const std::string presetName = preset.substr(prefix.size());
			if (ImGui::Selectable(presetName.c_str(), presetName == selected)) applyGroupPreset(presetName, group);
		}
		ImGui::EndCombo();
	}
	ImGui::PopStyleColor(5);
	if (!canUseGroup) ImGui::EndDisabled();
	ImGui::PopFont();
	ImGui::PopID();
}

void ofApp::drawParameter(const std::string &name, const RemoteUIParam &p, const FloatTimeline *timeline) {
	auto & style = ImGui::GetStyle();
	ImGui::PushID(name.c_str());
	ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * parameterFontScale(rowHeight));
	std::optional<RemoteUIParam> edited;
	bool timelinePlaying = timeline && isTimelinePlaying(name);
	const float contentWidth = std::max(1.f, ImGui::GetContentRegionAvail().x - 6.f);
	const float controlLabelGap = std::min(contentWidth - 1.f, style.ItemSpacing.x + 4.f * parameterFontScale(rowHeight));
	const float splitWidth = contentWidth - controlLabelGap;
	const float labelWidth = splitWidth * .4f;
	const float controlWidth = splitWidth * .6f;
	const float controlStartX = ImGui::GetCursorScreenPos().x;
	const float rectRounding = style.FrameRounding;
	ImGui::SetNextItemWidth(controlWidth);
	// RUI_NEW_COLOR() changes the background alpha of subsequent parameters.
	if (p.a) {
		const ImVec2 rowMin = ImGui::GetCursorScreenPos();
		const ImVec2 rowMax(rowMin.x + contentWidth, rowMin.y + ImGui::GetFrameHeight());
		ImGui::GetWindowDrawList()->AddRectFilled(rowMin, rowMax, IM_COL32(p.r, p.g, p.b, p.a), rectRounding);
	}
	// Lighten the controls behind dark text and darken them behind light text.
	const float frame = style.Colors[ImGuiCol_Text].x < .5f ? 1.f : .08f;
	ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(frame, frame, frame, .25f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(frame, frame, frame, .38f));
	ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(frame, frame, frame, .48f));
	const bool coloredSlider = p.a && ((p.type == REMOTEUI_PARAM_FLOAT && p.minFloat < p.maxFloat) ||
		(p.type == REMOTEUI_PARAM_INT && p.minInt < p.maxInt));
	if (coloredSlider) {
		const float r = p.r / 255.f, g = p.g / 255.f, b = p.b / 255.f;
		ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(.22f + .48f * r, .22f + .48f * g, .22f + .48f * b, 1.f));
		ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(.35f + .42f * r, .35f + .42f * g, .35f + .42f * b, 1.f));
	}
	auto drawNumericSlider = [&](auto &value, auto min, auto max, auto drawSlider) {
		ImGuiIO &io = ImGui::GetIO();
		const float realMouseX = io.MousePos.x;
		const auto previousValue = value;
		const bool tracking = activeMouseSlider == name && ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsMousePosValid();
		const ImVec2 sliderPos = ImGui::GetCursorScreenPos();
		const float sliderWidth = ImGui::CalcItemWidth();
		const bool startRelative = io.KeyShift && !io.KeyCtrl && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
			ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(sliderPos, ImVec2(sliderPos.x + sliderWidth, sliderPos.y + ImGui::GetFrameHeight()));
		if (startRelative) {
			// Start the native slider drag at the grab center instead of the click position.
			constexpr float grabInset = 2.f;
			const float trackWidth = std::max(0.f, sliderWidth - 2.f * grabInset);
			const double range = static_cast<double>(max) - min;
			float grabWidth = style.GrabMinSize;
			if constexpr (std::is_integral_v<decltype(min)>) {
				grabWidth = std::max(grabWidth, static_cast<float>(trackWidth / (range + 1.0)));
			}
			grabWidth = std::min(grabWidth, trackWidth);
			const float fraction = static_cast<float>(std::clamp((static_cast<double>(value) - min) / range, 0.0, 1.0));
			io.MousePos.x = sliderPos.x + grabInset + grabWidth * .5f + (trackWidth - grabWidth) * fraction;
		} else if (tracking) {
			if (io.KeyAlt || relativeSliderTracking) {
				relativeSliderTracking = true;
				virtualSliderMouseX = std::clamp(virtualSliderMouseX + io.MouseDelta.x * (io.KeyAlt ? .01f : 1.f), controlStartX, controlStartX + controlWidth);
				io.MousePos.x = virtualSliderMouseX;
			} else {
				virtualSliderMouseX = realMouseX;
			}
		}
		const bool changed = drawSlider();
		const float sliderMouseX = io.MousePos.x;
		io.MousePos.x = realMouseX;
		const bool activated = ImGui::IsItemActivated() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && !io.KeyCtrl;
		if (activated) {
			activeMouseSlider = name;
			virtualSliderMouseX = sliderMouseX;
			relativeSliderTracking = startRelative;
		}
		if (ImGui::IsItemDeactivated() && activeMouseSlider == name) {
			client.sendSliderReleased(name);
			activeMouseSlider.clear();
			relativeSliderTracking = false;
		}
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
			ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
			ImGui::SetTooltip("Shift-drag anywhere on the slider to adjust without jumping.\nHold Option / Alt while dragging for fine adjustment.");
		}
		if ((activated && startRelative) || (tracking && relativeSliderTracking && io.MouseDelta.x == 0.f && ImGui::IsItemActive())) {
			value = previousValue;
			return false;
		}
		return changed;
	};
	switch (p.type) {
		case REMOTEUI_PARAM_BOOL: {
			const ImVec2 pos = ImGui::GetCursorScreenPos();
			const float frameHeight = ImGui::GetFrameHeight();
			ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + controlWidth, pos.y + frameHeight),
				ImGui::GetColorU32(ImGuiCol_FrameBg), rectRounding);
			const float horizontalPadding = style.FramePadding.x;
			const float buttonWidth = std::min(controlWidth, std::max(frameHeight * 2.f, ImGui::CalcTextSize("OFF").x + horizontalPadding * 2.f));
			const float buttonHeight = sliderGrabHeight(frameHeight);
			ImGui::Dummy(ImVec2(0.f, frameHeight));
			ImGui::SameLine(0.f, 0.f);
			ImGui::SetCursorScreenPos(ImVec2(pos.x + (controlWidth - buttonWidth) * .5f, pos.y + (frameHeight - buttonHeight) * .5f));
			const float r = p.a ? p.r / 255.f : .5f, g = p.a ? p.g / 255.f : .5f, b = p.a ? p.b / 255.f : .5f;
			const float tint = p.boolVal ? .45f : .10f;
			const float base = p.boolVal ? .16f : .18f;
			ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(base + tint * r, base + tint * g, base + tint * b, 1.f));
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(base + .08f + tint * r, base + .08f + tint * g, base + .08f + tint * b, 1.f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(base + .14f + tint * r, base + .14f + tint * g, base + .14f + tint * b, 1.f));
			ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
			const bool pressed = ImGui::Button("###value", ImVec2(buttonWidth, buttonHeight));
			if (pressed) edited.emplace(p).boolVal = !p.boolVal;
			ImGui::PopStyleColor(3);
			ImGui::PopStyleVar();
			if (ImGui::IsItemVisible()) {
				const char *label = p.boolVal != pressed ? "ON" : "OFF";
				ImFont *font = ImGui::GetFont();
				const float labelSize = std::min(ImGui::GetFontSize(), buttonHeight);
				const float textWidth = font->CalcTextSizeA(labelSize, FLT_MAX, 0.f, label).x;
				const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
				const ImVec2 textPos(min.x + (buttonWidth - textWidth) * .5f, min.y + (buttonHeight - labelSize) * .5f);
				ImDrawList *drawList = ImGui::GetWindowDrawList();
				const ImVec4 textClip(min.x, min.y, max.x, max.y);
				drawList->AddText(font, labelSize, textPos, ImGui::GetColorU32(ImVec4(1.f, 1.f, 1.f, 1.f)), label, nullptr, 0.f, &textClip);
			}
			break;
		}
		case REMOTEUI_PARAM_FLOAT: {
			float value = p.floatVal;
			ImGui::BeginDisabled(timelinePlaying);
			const bool changed = p.minFloat < p.maxFloat
				? drawNumericSlider(value, p.minFloat, p.maxFloat, [&] { return ImGui::SliderFloat("##value", &value, p.minFloat, p.maxFloat, "%.4g"); })
				: ImGui::DragFloat("##value", &value, 0.01f, 0, 0, "%.4g");
			ImGui::EndDisabled();
			if (changed) edited.emplace(p).floatVal = value;
			break;
		}
		case REMOTEUI_PARAM_INT: {
			int value = p.intVal;
			const bool changed = p.minInt < p.maxInt
				? drawNumericSlider(value, p.minInt, p.maxInt, [&] { return ImGui::SliderInt("##value", &value, p.minInt, p.maxInt); })
				: ImGui::InputInt("##value", &value);
			if (changed) edited.emplace(p).intVal = value;
			break;
		}
		case REMOTEUI_PARAM_ENUM: {
			int index = p.intVal - p.minInt;
			const char *preview = index >= 0 && index < (int)p.enumList.size() ? p.enumList[index].c_str() : "(invalid)";
			const float frameHeight = ImGui::GetFrameHeight();
			const float comboHeight = sliderGrabHeight(frameHeight);
			const float comboInset = (frameHeight - comboHeight) * .5f;
			const float comboY = ImGui::GetCursorScreenPos().y + comboInset;
			const float leftInset = std::min(comboInset, std::max(0.f, controlWidth - 1.f));
			ImGui::Dummy(ImVec2(0.f, frameHeight));
			ImGui::SameLine(0.f, 0.f);
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + leftInset);
			ImGui::SetNextItemWidth(controlWidth - leftInset);
			if (drawControlAtHeight(comboHeight, comboY, [&] { return ImGui::BeginCombo("##value", preview); })) {
				for (int i = 0; i < (int)p.enumList.size(); ++i) {
					ImGui::PushID(i);
					if (ImGui::Selectable(p.enumList[i].c_str(), i == index)) edited.emplace(p).intVal = p.minInt + i;
					ImGui::PopID();
				}
				ImGui::EndCombo();
			}
			break;
		}
		case REMOTEUI_PARAM_STRING: {
			char value[4096];
			const size_t length = std::min(p.stringVal.size(), sizeof(value) - 1);
			std::memcpy(value, p.stringVal.data(), length);
			value[length] = '\0';
			ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, std::max(1.f, style.FrameBorderSize));
			ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(p.r / 755.f, p.g / 755.f, p.b / 755.f, .5f));
			ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputText, false);
			if (ImGui::InputText("##value", value, sizeof(value))) edited.emplace(p).stringVal = value;
			ImGui::PopItemFlag();
			ImGui::PopStyleColor();
			ImGui::PopStyleVar();
			break;
		}
		case REMOTEUI_PARAM_COLOR: {
			float color[4] = {p.redVal / 255.f, p.greenVal / 255.f, p.blueVal / 255.f, p.alphaVal / 255.f};
			const ImVec2 rowPos = ImGui::GetCursorScreenPos();
			const float frameHeight = ImGui::GetFrameHeight();
			const float colorHeight = sliderGrabHeight(frameHeight);
			const float inset = (frameHeight - colorHeight) * .5f;
			const float leftInset = std::min(inset, std::max(0.f, controlWidth - 1.f));
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + leftInset);
			if (drawControlAtHeight(colorHeight, rowPos.y + inset, [&] { return drawColorEditor(color, controlWidth - leftInset, colorParamsUseHsv); })) {
				auto &changed = edited.emplace(p);
				changed.redVal = (unsigned char)(std::clamp(color[0], 0.f, 1.f) * 255.f + .5f);
				changed.greenVal = (unsigned char)(std::clamp(color[1], 0.f, 1.f) * 255.f + .5f);
				changed.blueVal = (unsigned char)(std::clamp(color[2], 0.f, 1.f) * 255.f + .5f);
				changed.alphaVal = (unsigned char)(std::clamp(color[3], 0.f, 1.f) * 255.f + .5f);
			}
			// Lay out the color controls on their own line before reserving the full row.
			ImGui::SetCursorScreenPos(rowPos);
			ImGui::Dummy(ImVec2(controlWidth, frameHeight));
			break;
		}
		default: ImGui::TextDisabled("%s", paramTypeName(p.type)); break;
	}
	if (coloredSlider) ImGui::PopStyleColor(2);
	ImGui::PopStyleColor(3);
	ImGui::SameLine(0.f, controlLabelGap);
	if (p.type == REMOTEUI_PARAM_BOOL) {
		const ImVec2 pos = ImGui::GetCursorScreenPos();
		ImGui::SetCursorScreenPos(ImVec2(std::max(pos.x, controlStartX + controlWidth + controlLabelGap), pos.y));
	}
	ImGui::AlignTextToFramePadding();
	const bool blinkBinding = blinkingBoundParams.count(name) != 0;
	const bool temporaryHighlight = blinkBinding || diffParams.count(name);
	const bool showChangeMarker = highlightChangesSinceLoad && changedSinceLoad.count(name);
	const float r = p.a ? p.r / 255.f : .5f, g = p.a ? p.g / 255.f : .5f, b = p.a ? p.b / 255.f : .5f;
	float highlightPulse = 0.f;
	if (blinkBinding) {
		highlightPulse = .5f + .5f * std::sin((boundBlinkUntil - static_cast<float>(glfwGetTime())) * 3.14159265f * 2.f);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 1.f, 1.f, 1.f));
	} else if (temporaryHighlight) { //shows a param is different than what it was
		// Pulse between white and a light tint of the parameter color.
		highlightPulse = .5f + .5f * std::sin(3.0f * static_cast<float>(glfwGetTime()) * 3.14159265f);
		ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f - .3f * (1.f - r) * highlightPulse, 1.f - .3f * (1.f - g) * highlightPulse, 1.f - .3f * (1.f - b) * highlightPulse, 1.f));
	}
	const ImVec2 labelPos = ImGui::GetCursorScreenPos();
	const float halfSpacing = style.ItemSpacing.x * .5f;
	const float labelPadding = 3.f * parameterFontScale(rowHeight);
	const float clippedLabelWidth = std::max(1.f, std::min(labelWidth, ImGui::GetContentRegionAvail().x - 6.f - style.ItemSpacing.x));
	const ImVec2 windowPos = ImGui::GetWindowPos(), windowSize = ImGui::GetWindowSize();
	ImGui::PushStyleVar(ImGuiStyleVar_SelectableRounding, 5.f);
	const float glow = temporaryHighlight ? .25f * highlightPulse : 0.f;
	ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(.12f + .4f * r + glow * r, .12f + .4f * g + glow * g, .12f + .4f * b + glow * b, 1.f));
	ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(.16f + .62f * r + glow * r, .16f + .62f * g + glow * g, .16f + .62f * b + glow * b, 1.f));
	ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(.20f + .48f * r + glow * r, .20f + .48f * g + glow * g, .20f + .48f * b + glow * b, 1.f));
	const float lineHeight = ImGui::GetTextLineHeight();
	const float textLeft = labelPos.x + labelPadding;
	const float textRight = std::max(textLeft, labelPos.x + clippedLabelWidth - labelPadding);
	const bool missingFromPreset = missingPresetParams.count(name) != 0;
	const float warningSize = ImGui::GetFontSize();
	const float warningSpace = missingFromPreset ? warningSize + labelPadding : 0.f;
	const float previewWidth = std::min(warningSize * 3.8f, (textRight - textLeft - warningSpace) * .62f);
	const bool showPreview = timeline && previewWidth >= lineHeight * 1.45f;
	const float previewRight = controlStartX + contentWidth + halfSpacing * 0.25f;
	const float previewLeft = previewRight - previewWidth;
	const float labelRight = showPreview ? previewLeft - labelPadding : textRight;
	const float labelTextRight = std::max(textLeft, labelRight - warningSpace);
	const float labelHitWidth = showPreview ? std::max(1.f, previewLeft - labelPos.x - halfSpacing) : clippedLabelWidth;
	const float clipRight = showPreview ? previewRight : labelPos.x + clippedLabelWidth + halfSpacing;
	ImGui::PushClipRect(ImVec2(labelPos.x - halfSpacing, windowPos.y), ImVec2(clipRight, windowPos.y + windowSize.y), true);
	const bool learning = controllers.learning && !controllers.learning->remixFader && controllers.learning->name == name;
	const bool labelClicked = ImGui::Selectable("##parameter-label", learning || temporaryHighlight, 0,
		ImVec2(labelHitWidth, lineHeight));
	const bool labelHovered = ImGui::IsItemHovered();
	const ImVec2 itemMin = ImGui::GetItemRectMin();
	ImGui::OpenPopupOnItemClick("parameter-context");
	const float textY = itemMin.y + std::floor(style.ItemSpacing.y * .5f);
	const bool watched = client.isParamWatched(name);
	viewHasWatchedParams |= watched;
	if (showPreview) {
		// Reuse the slider's frame height so the preview shares the label's vertical center.
		const float frameHeight = ImGui::GetFrameHeight();
		ImGui::SameLine();
		ImGui::SetCursorScreenPos(ImVec2(previewLeft, labelPos.y));
		ImGui::BeginDisabled(!receivedFullSync || !client.isReadyToSend());
		ImGui::PushStyleColor(ImGuiCol_NavCursor, IM_COL32(0, 0, 0, 0));
		if (ImGui::InvisibleButton(timelinePlaying ? "Pause timeline###timeline-playback" : "Play timeline###timeline-playback",
			ImVec2(previewWidth, frameHeight), ImGuiButtonFlags_EnableNav)) {
			if (timelinePlaying) pauseTimeline(name, *timeline);
			else startTimeline(name, timelinePosition(name, *timeline));
			timelinePlaying = isTimelinePlaying(name);
		}
		ImGui::PopStyleColor();
		if (ImGui::IsItemVisible()) {
			drawTimelineSparkline(*ImGui::GetWindowDrawList(), *timeline, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
				timelinePosition(name, *timeline), timelinePlaying, ImGui::IsItemHovered(), ImGui::IsItemActive(),
				ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
		}
		ImGui::EndDisabled();
		ImGui::OpenPopupOnItemClick("parameter-context");
	}
	ImGui::PopClipRect();
	ImDrawList *drawList = ImGui::GetWindowDrawList();
	// Clip glyphs on the CPU so each label can share a draw command with the surrounding rows.
	if (labelTextRight > textLeft) {
		const ImVec4 textClip(labelPos.x - halfSpacing, windowPos.y, labelTextRight, windowPos.y + windowSize.y);
		drawList->AddText(nullptr, 0.f, ImVec2(textLeft, textY), ImGui::GetColorU32(ImGuiCol_Text),
			name.c_str(), name.c_str() + name.size(), 0.f, &textClip);
	}
	if (missingFromPreset && std::sin(static_cast<float>(glfwGetTime()) * 3.14159265f * 4.f) >= 0.f) {
		drawList->PushClipRect(ImVec2(labelPos.x - halfSpacing, windowPos.y), ImVec2(clipRight, windowPos.y + windowSize.y), true);
		const float x = labelRight - warningSize, y = textY;
		const ImU32 yellow = IM_COL32(255, 195, 32, 255), dark = IM_COL32(35, 30, 15, 255);
		drawList->AddTriangleFilled(ImVec2(x + warningSize * .5f, y), ImVec2(x + warningSize, y + warningSize), ImVec2(x, y + warningSize), yellow);
		drawList->AddLine(ImVec2(x + warningSize * .5f, y + warningSize * .32f), ImVec2(x + warningSize * .5f, y + warningSize * .65f), dark, std::max(1.f, warningSize * .1f));
		drawList->AddCircleFilled(ImVec2(x + warningSize * .5f, y + warningSize * .79f), std::max(1.f, warningSize * .06f), dark);
		drawList->PopClipRect();
	}
	const float markerY = textY + lineHeight * .5f;
	const float markerRadius = lineHeight * .18f;
	const float markerGap = std::max(1.f, lineHeight * .09f);
	const float markerX = textLeft - markerGap - markerRadius;
	if (showChangeMarker) {
		const ImU32 color = ImGui::GetColorU32(ImVec4(1.f, .60f, .60f, .15f + .85f * changedHighlightPulse));
		const float dx = markerRadius * .5f, dy = markerRadius * .866f;
		const float thickness = std::max(1.f, lineHeight * .08f);
		drawList->AddLine(ImVec2(markerX - markerRadius, markerY), ImVec2(markerX + markerRadius, markerY), color, thickness);
		drawList->AddLine(ImVec2(markerX - dx, markerY - dy), ImVec2(markerX + dx, markerY + dy), color, thickness);
		drawList->AddLine(ImVec2(markerX - dx, markerY + dy), ImVec2(markerX + dx, markerY - dy), color, thickness);
	}
	if (watched) {
		const float radius = lineHeight * .15f;
		const float watchX = showChangeMarker ? markerX - markerRadius - markerGap - radius : labelPos.x - radius;
		const ImVec2 center(watchX, markerY);
		const float pulse = .5f + .5f * std::sin(static_cast<float>(glfwGetTime()) * 10.f);
		const ImU32 starColor = ImGui::GetColorU32(ImVec4(.35f + .55f * r, .35f + .55f * g, .35f + .55f * b, pulse));
		drawList->AddCircleFilled(center, radius, starColor, 10);
	}
	ImGui::PopStyleColor(3);
	ImGui::PopStyleVar();
	const bool canBind = p.type == REMOTEUI_PARAM_BOOL || p.type == REMOTEUI_PARAM_FLOAT || p.type == REMOTEUI_PARAM_INT || p.type == REMOTEUI_PARAM_ENUM || p.type == REMOTEUI_PARAM_COLOR;
	if (labelClicked && canBind) {
		controllers.beginLearn({name});
		bindingPopupRequested = true;
	}
	if (temporaryHighlight) ImGui::PopStyleColor();
	ImGui::PopFont();
	if (ImGui::IsPopupOpen("parameter-context")) {
		ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 8.f);
		ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f, 8.f));
		ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.f, 0.f, 0.f, 1.f));
		if (ImGui::BeginPopup("parameter-context")) {
			const RemoteUIParam popupValue = edited ? *edited : p;
			if (ImGui::MenuItem("Copy parameter name"))
				ImGui::SetClipboardText(name.c_str());

			if (popupValue.type == REMOTEUI_PARAM_FLOAT) {
				if (ImGui::MenuItem("Edit Timeline", nullptr, false, receivedFullSync && client.isReadyToSend()))
					openFloatTimeline(name);
				if (timeline && !showPreview && ImGui::MenuItem(timelinePlaying ? "Pause Timeline" : "Play Timeline",
					nullptr, false, receivedFullSync && client.isReadyToSend())) {
					if (timelinePlaying) pauseTimeline(name, *timeline);
					else startTimeline(name, timelinePosition(name, *timeline));
				}
				if (timeline && ImGui::MenuItem("Delete Timeline…"))
					timelineToDelete = name;
				if (timeline && ImGui::BeginMenu("Parameter Details")) {
					drawParameterDetails(name, popupValue, false);
					ImGui::EndMenu();
				}
			}

			drawParameterHistoryItem(name, popupValue, false);
			drawParameterHistoryItem(name, popupValue, true);

			const auto baseline = changeBaseline.find(name);
			const bool changed = baseline != changeBaseline.end() && popupValue.type == baseline->second.type && !sameParameterValue(popupValue, baseline->second);

			if (ImGui::MenuItem("Restore parameter value", nullptr, false, client.isReadyToSend() && changed)) {
				RemoteUIParam restored = popupValue;
				if (copyParameterValue(restored, baseline->second)) {
					sendEditedParam(name, restored);
					appendLog("Restored baseline value for \"" + name + "\"");
				}
			}

			if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
				if (!changed) ImGui::SetTooltip("Restores the value from the first sync or last acknowledged save.\n\nThis parameter has not changed since then.");
				else ImGui::SetTooltip("Restores the value from the first sync or last acknowledged save.");
			}

			if (ImGui::MenuItem("Watch parameter on Server", nullptr, watched, client.isReadyToSend()))
				client.setParamWatched(name, !watched);

			if (popupValue.type == REMOTEUI_PARAM_COLOR && ImGui::MenuItem("Copy as RGBA uint8")) {
				const std::string rgba = std::to_string(popupValue.redVal) + ", " + std::to_string(popupValue.greenVal) + "," +
					std::to_string(popupValue.blueVal) + "" + std::to_string(popupValue.alphaVal);
				ImGui::SetClipboardText(rgba.c_str());
			}

			if (popupValue.type == REMOTEUI_PARAM_COLOR && ImGui::MenuItem("Copy as RGBA hex")) {
				char hex[10];
				std::snprintf(hex, sizeof(hex), "#%02X%02X%02X%02X", popupValue.redVal, popupValue.greenVal, popupValue.blueVal, popupValue.alphaVal);
				ImGui::SetClipboardText(hex);
			}

			if (popupValue.type == REMOTEUI_PARAM_COLOR && ImGui::MenuItem("Copy as RGBA float")) {
				const std::string rgba = std::to_string(popupValue.redVal/255.0f) + "," + std::to_string(popupValue.greenVal/255.0f) + "," +
					std::to_string(popupValue.blueVal/255.0f) + ", " + std::to_string(popupValue.alphaVal/255.0f);
				ImGui::SetClipboardText(rgba.c_str());
			}

			ImGui::EndPopup();
		}
		ImGui::PopStyleColor();
		ImGui::PopStyleVar(3);
	}
	if (labelHovered && !ImGui::IsPopupOpen("parameter-context")) {
		ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
		if (ImGui::BeginTooltip()) {
			const float wrapWidth = ImGui::CalcTextSize("abcdefghijklmnopqrstuvwxyz").x * (60.f / 26.f);
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapWidth);
			drawParameterDetails(name, edited ? *edited : p, canBind);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	if (edited) sendEditedParam(name, *edited);
	ImGui::PopID();
}

void ofApp::drawParameterDetails(const std::string &name, const RemoteUIParam &p, bool canBind) {
	ImGui::Text("Param: \"%s\"",name.c_str());
	ImGui::Text("Type: %s", paramTypeName(p.type));
	if (missingPresetParams.count(name)) ImGui::TextUnformatted("This parameter was not defined in the loaded preset.");

	if (p.type == REMOTEUI_PARAM_FLOAT && p.minFloat < p.maxFloat)
		ImGui::Text("Range: [%.6g .. %.6g]", p.minFloat, p.maxFloat);
	else if ((p.type == REMOTEUI_PARAM_INT || p.type == REMOTEUI_PARAM_ENUM) && p.minInt < p.maxInt )
		ImGui::Text("Range: [%d .. %d]", p.minInt, p.maxInt);
	else if (p.type == REMOTEUI_PARAM_COLOR){
		static char hexBuffer[10];
		std::snprintf(hexBuffer, sizeof(hexBuffer), "#%02X%02X%02X%02X", p.redVal, p.greenVal, p.blueVal, p.alphaVal);
		ImGui::Text("RGBA hex: %s", hexBuffer);
	}

	if (changedSinceLoad.count(name) && p.lastModifiedUnix > 0) {
		const std::time_t modified = static_cast<std::time_t>(p.lastModifiedUnix);
		if (const std::tm *localTime = std::localtime(&modified)) {
			char formattedTime[32] = {};
			if (std::strftime(formattedTime, sizeof(formattedTime), "%H:%M %d %b", localTime))
				ImGui::Text("Last Modified: %s", formattedTime);
		}
	}
	const auto baseline = changeBaseline.find(name);
	const bool changed = baseline != changeBaseline.end() && p.type == baseline->second.type && !sameParameterValue(p, baseline->second);
	if(changed){
		std::string tt = "Original Value: " + baseline->second.getValueAsString();
		ImGui::TextUnformatted(tt.c_str());
	}

	if (!p.description.empty()) {
		ImGui::Text("Description: %s", p.description.c_str());
	}

	if (canBind) {
		ImGui::Dummy(ImVec2(0.f, ImGui::GetTextLineHeight() * .3f));
		ImGui::Separator();
		ImGui::Dummy(ImVec2(0.f, ImGui::GetTextLineHeight() * .2f));
		ImGui::TextUnformatted("[ Click to bind a MIDI or joystick control ]");
	}
}

void ofApp::sendParameterValue(const std::string &name, const RemoteUIParam &param) {
	// Don't count a local edit again when a pending preset finishes syncing.
	if (presetReplyPending) previousParams.erase(name);
	if (client.paramExistsForName(name) && !param.isEqualTo(client.getParamForName(name))) {
		groupPresetSelection[param.group].clear();
		selectedPreset.clear();
	}
	client.sendUntrackedParamUpdate(param, name);
	updateChangedParameter(name);
}

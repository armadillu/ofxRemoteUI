#pragma once

#include "imgui.h"

#include <algorithm>
#include <array>
#include <utility>
#include <cmath>

namespace ofxRemoteUIImGuiStyle {

struct WindowPalette {
	explicit WindowPalette(const ImVec4 &background) {
		const auto linear = [](float channel) {
			channel = std::clamp(channel, 0.f, 1.f);
			return channel <= .04045f ? channel / 12.92f : std::pow((channel + .055f) / 1.055f, 2.4f);
		};
		light = .2126f * linear(background.x) + .7152f * linear(background.y) + .0722f * linear(background.z) > .179f;
		float value;
		ImGui::ColorConvertRGBtoHSV(background.x, background.y, background.z, hue, saturation, value);
	}

	ImVec4 tone(float brightness, float alpha = 1.f) const {
		if (light) brightness = 1.f - brightness;
		ImVec4 color(0.f, 0.f, 0.f, alpha);
		ImGui::ColorConvertHSVtoRGB(hue, saturation * .8f, brightness, color.x, color.y, color.z);
		return color;
	}

	bool light;
	float hue, saturation;
};

inline ImVec4 defaultWindowColor() {
	return {47.f / 255.f, 47.f / 255.f, 54.f / 255.f, 1.f};
}

inline ImVec4 menuBarColor(const ImVec4 &background) {
	return {background.x * .88f, background.y * .88f, background.z * .88f, 1.f};
}

inline auto dockColors(const ImVec4 &background) {
	const WindowPalette palette(background);
	const auto title = menuBarColor(background);
	return std::array<std::pair<ImGuiCol, ImVec4>, 10>{{
		{ImGuiCol_TitleBg, title},
		{ImGuiCol_TitleBgActive, title},
		{ImGuiCol_TitleBgCollapsed, title},
		{ImGuiCol_Tab, palette.tone(.24f)},
		{ImGuiCol_TabHovered, palette.tone(.40f)},
		{ImGuiCol_TabSelected, palette.tone(.34f)},
		{ImGuiCol_TabSelectedOverline, palette.tone(.55f)},
		{ImGuiCol_TabDimmed, palette.tone(.18f)},
		{ImGuiCol_TabDimmedSelected, palette.tone(.26f)},
		{ImGuiCol_TabDimmedSelectedOverline, palette.tone(.40f)},
	}};
}

inline ImVec4 menuBorderColor(const ImVec4 &popup) {
	const float luminance = .2126f * popup.x + .7152f * popup.y + .0722f * popup.z;
	const float border = luminance < .5f ? .72f : .24f;
	return {border, border, border, 1.f};
}

inline void pushGroupButtonColors(float r, float g, float b) {
	ImGui::PushStyleColor(ImGuiCol_Button, {.08f + r * .35f, .08f + g * .35f, .08f + b * .35f, 1.f});
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {.16f + r * .45f, .16f + g * .45f, .16f + b * .45f, 1.f});
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, {.22f + r * .5f, .22f + g * .5f, .22f + b * .5f, 1.f});
}

inline bool drawSlotButton(const char *label, ImVec2 size, float fontSize, bool filled, bool enabled) {
	ImGui::PushFont(nullptr, fontSize * .83f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.f, 0.f));
	ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
	ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 1.f, 1.f, .1f));
	ImGui::PushStyleColor(ImGuiCol_Button,
		filled ? ImGui::GetStyleColorVec4(ImGuiCol_CheckboxSelectedBg) : ImVec4(0.f, 0.f, 0.f, .1f));
	ImGui::BeginDisabled(!enabled);
	const bool pressed = ImGui::Button(label, size);
	ImGui::EndDisabled();
	ImGui::PopStyleColor(2);
	ImGui::PopStyleVar(2);
	ImGui::PopFont();
	return pressed;
}

} // namespace ofxRemoteUIImGuiStyle

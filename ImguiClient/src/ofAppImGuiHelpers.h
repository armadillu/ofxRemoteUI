#pragma once

#include "ofxRemoteUIClient.h"
#include "imgui.h"

namespace ofAppImGuiHelpers {

bool sameParameterValue(const RemoteUIParam &a, const RemoteUIParam &b);

bool copyParameterValue(RemoteUIParam &target, const RemoteUIParam &source);

float parameterFontScale(float rowHeight);

void prepareSecondaryWindow();

void applyWindowColor(const float color[4]);

const char *paramTypeName(RemoteUIParamType type);

float presetNameInputWidth();
float boundBlinkDurationSeconds();
float presetDiffHighlightDurationSeconds();
}

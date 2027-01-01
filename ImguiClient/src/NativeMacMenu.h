#pragma once
#include <array>
#include <functional>
namespace NativeMacMenu {
enum Command { Connect = 1, Refresh, Save, RestoreLaunch, RestoreDefaults, OpenLocal, CopyValues, PasteValues, BlinkMidi, BlinkUsb, ToggleAllGroups, HighlightChanged, ActivityPanel, ServerLogPanel, PreferencesPanel, BindingsPanel, ImGuiDemoPanel, StyleEditorPanel, RemoveAllWatches, MetricsDebuggerPanel, Undo, Redo, AboutPanel, PlayAllTimelines, PauseAllTimelines, RestartAllTimelines,
	RemixPanel, LoadSlot1, LoadSlot2, LoadSlot3, LoadSlot4, LoadSlot5, LoadSlot6, LoadSlot7 };
using Action = std::function<void(Command)>;
bool setup(Action handler);
void update(bool connected, bool activity, bool serverLog, bool preferences, bool bindings, bool highlightChanged, bool canUndo, bool canRedo);
void updateTimeline(bool canPlay, bool canPause, bool canRestart);
void updateSlots(const std::array<bool, LoadSlot7 - LoadSlot1 + 1> &enabled, bool showRemix);
void shutdown();
}

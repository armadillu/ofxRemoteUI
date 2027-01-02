#pragma once

struct GLFWwindow;
struct ImFont;

// Host for Dear ImGui's upstream GLFW + OpenGL3 backends.
// The client owns its ImGui widgets; this class only manages context/frame/render glue.
class ofxRemoteUIClient_ImGui {
public:
	bool setup(GLFWwindow *window, bool docking = true, bool multiViewport = true);
	void begin(float scrollGain = 1.f);
	void end();
	void shutdown();
	void setFloating(bool enabled);
	bool hasFocus() const;
	bool isSetup() const { return contextCreated; }
	ImFont *getGroupHeaderFont() const { return groupHeaderFont; }

private:
	GLFWwindow *mainWindow = nullptr;
	ImFont *groupHeaderFont = nullptr;
	bool contextCreated = false;
	bool platformBackendReady = false;
	bool rendererBackendReady = false;
	bool multiViewportEnabled = false;
};

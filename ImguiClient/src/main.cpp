#include "ofApp.h"
#include "NativeMacFileOpen.h"
#include "ClientPaths.h"
#include <GLFW/glfw3.h>

#include <fstream>
#include <string>

namespace {
struct SavedWindowGeometry {
	int width = 1280;
	int height = 800;
	int x = 0;
	int y = 0;
	bool hasPosition = false;
};

SavedWindowGeometry loadWindowGeometry() {
	SavedWindowGeometry geometry;
	std::ifstream in(ClientPaths::existingSettingsFile("remoteui-imgui-client.ini"));
	std::string line;
	while (std::getline(in, line)) {
		const auto separator = line.find('=');
		if (separator == std::string::npos) continue;
		const std::string key = line.substr(0, separator);
		try {
			const int value = std::stoi(line.substr(separator + 1));
			if (key == "windowWidth") geometry.width = std::clamp(value, 320, 16384);
			else if (key == "windowHeight") geometry.height = std::clamp(value, 240, 16384);
			else if (key == "windowX") { geometry.x = value; geometry.hasPosition = true; }
			else if (key == "windowY") { geometry.y = value; geometry.hasPosition = true; }
		} catch (...) {
			// Ignore invalid geometry entries and use the default for that field.
		}
	}
	return geometry;
}
}

static ofApp &appFor(GLFWwindow *window) {
	return *static_cast<ofApp *>(glfwGetWindowUserPointer(window));
}

static int run(GLFWwindow *window, int argc, char **argv) {
	ofApp app;
	glfwSetWindowUserPointer(window, &app);
	// The ImGui backend chains callbacks already installed on the main window.
	glfwSetWindowRefreshCallback(window, [](GLFWwindow *w) { appFor(w).invalidateView(); });
	glfwSetWindowFocusCallback(window, [](GLFWwindow *w, int) { appFor(w).invalidateView(); });
	glfwSetCursorEnterCallback(window, [](GLFWwindow *w, int) { appFor(w).invalidateView(); });
	glfwSetCursorPosCallback(window, [](GLFWwindow *w, double, double) { appFor(w).invalidateView(); });
	glfwSetScrollCallback(window, [](GLFWwindow *w, double, double) { appFor(w).invalidateView(); });
	glfwSetMouseButtonCallback(window, [](GLFWwindow *w, int, int, int) { appFor(w).invalidateView(); });
	glfwSetKeyCallback(window, [](GLFWwindow *w, int, int, int, int) { appFor(w).invalidateView(); });
	glfwSetCharCallback(window, [](GLFWwindow *w, unsigned int) { appFor(w).invalidateView(); });
	glfwSetDropCallback(window, [](GLFWwindow *w, int count, const char **paths) {
		for (int i = 0; i < count; ++i) appFor(w).openFile(paths[i]);
	});
	if (!app.setup(window)) return 1;
	// Native live resize can keep glfwPollEvents() on the stack for the entire drag.
	// Lay out and present each new framebuffer without running the paced update loop.
	glfwSetFramebufferSizeCallback(window, [](GLFWwindow *w, int, int) {
		auto &app = appFor(w);
		app.invalidateView();
		app.draw();
	});
	for (int i = 1; i < argc; ++i) {
		if (std::filesystem::is_regular_file(argv[i])) app.openFile(argv[i]);
	}
	double previous = glfwGetTime();
	while (!glfwWindowShouldClose(window)) {
		glfwPollEvents();
		const double now = glfwGetTime();
		app.update(static_cast<float>(now - previous));
		previous = now;
		app.draw();
	}
	glfwSetFramebufferSizeCallback(window, nullptr);
	app.exit();
	return 0;
}

int main(int argc, char **argv) {
	glfwSetErrorCallback([](int code, const char *description) {
		std::cerr << "GLFW " << code << ": " << description << '\n';
	});
#ifdef TARGET_OSX
	NativeMacFileOpen::setup();
	glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);
#endif
	if (!glfwInit()) return 1;
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#ifdef TARGET_OSX
	glfwWindowHint(GLFW_COCOA_RETINA_FRAMEBUFFER, GLFW_TRUE);
#endif
	const auto geometry = loadWindowGeometry();
	GLFWwindow *window = glfwCreateWindow(geometry.width, geometry.height, "ofxRemoteUI Client", nullptr, nullptr);
	int result = 1;
	if (window) {
		if (geometry.hasPosition) glfwSetWindowPos(window, geometry.x, geometry.y);
		glfwMakeContextCurrent(window);
		glfwSwapInterval(1);
		try {
			result = run(window, argc, argv);
		} catch (const std::exception &error) {
			std::cerr << "RemoteUI client stopped: " << error.what() << '\n';
		}
		glfwDestroyWindow(window);
	}
	glfwTerminate();
	return result;
}

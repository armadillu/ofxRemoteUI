#include "ClientPaths.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <vector>
#elif defined(_WIN32)
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#else
#include <gtk/gtk.h>
#endif

namespace fs = std::filesystem;
namespace ClientPaths {
static fs::path executableDirectory() {
#ifdef __APPLE__
	uint32_t size = 0;
	_NSGetExecutablePath(nullptr, &size);
	std::vector<char> path(size);
	if (_NSGetExecutablePath(path.data(), &size) == 0) return fs::canonical(path.data()).parent_path();
#elif defined(_WIN32)
	wchar_t path[32768]{};
	if (GetModuleFileNameW(nullptr, path, 32768)) return fs::path(path).parent_path();
#else
	std::error_code error;
	auto exe = fs::read_symlink("/proc/self/exe", error);
	if (!error) return exe.parent_path();
#endif
	return fs::current_path();
}

fs::path dataDirectory() {
	const auto bin = executableDirectory();
#ifdef __APPLE__
	auto bundled = bin.parent_path() / "Resources/data";
	if (fs::is_directory(bundled)) return bundled;
#endif
	return bin / "data";
}

static fs::path settingsDirectory() {
	const char *home = std::getenv("HOME");
#ifdef __APPLE__
	auto directory = (home ? fs::path(home) : fs::current_path()) / "Library/Application Support";
#elif defined(_WIN32)
	const auto *config = _wgetenv(L"APPDATA");
	auto directory = config ? fs::path(config) : fs::current_path();
#else
	const char *config = std::getenv("XDG_CONFIG_HOME");
	auto directory = config && *config ? fs::path(config) : (home ? fs::path(home) : fs::current_path()) / ".config";
#endif
	directory /= "ofxRemoteUIClient";
	std::error_code error;
	fs::create_directories(directory, error);
	if (error) std::cerr << "Cannot create " << directory << ": " << error.message() << '\n';
	return directory;
}

std::string settingsFile(const std::string &name) {
	static const auto directory = settingsDirectory();
	return (directory / name).string();
}

std::string existingSettingsFile(const std::string &name) {
	const auto current = settingsFile(name);
	if (fs::exists(current)) return current;
#ifdef __APPLE__
	const auto legacy = fs::path(current).parent_path().parent_path() / "ofxRemoteUI ImGui Client" / name;
	if (fs::exists(legacy)) return legacy.string();
	const auto data = executableDirectory() / "../../../data" / name;
#else
	const auto data = dataDirectory() / name;
#endif
	return fs::exists(data) ? data.string() : current;
}

bool isBindingsFile(const std::string &path) {
	auto ext = fs::path(path).extension().string();
	std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return std::tolower(ch); });
	return ext == ".ctrlbind";
}

#ifdef _WIN32
std::string fileDialog(const char *title, const char *saveName) {
	wchar_t path[32768]{};
	if (saveName) fs::path(saveName).wstring().copy(path, 32767);
	const auto label = fs::path(title).wstring();
	OPENFILENAMEW dialog{};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = GetActiveWindow();
	dialog.lpstrTitle = label.c_str();
	dialog.lpstrFile = path;
	dialog.nMaxFile = 32768;
	dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (saveName ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
	if (saveName ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) return fs::path(path).string();
	return {};
}

void openProjectPage() {
	ShellExecuteW(nullptr, L"open", L"https://github.com/armadillu/ofxRemoteUI", nullptr, nullptr, SW_SHOWNORMAL);
}
#elif !defined(__APPLE__)
std::string fileDialog(const char *title, const char *saveName) {
	if (!gtk_init_check(nullptr, nullptr)) {
		std::cerr << "Cannot initialize GTK for file selection\n";
		return {};
	}
	auto *dialog = gtk_file_chooser_native_new(title, nullptr,
		saveName ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_OPEN, nullptr, nullptr);
	auto *chooser = GTK_FILE_CHOOSER(dialog);
	if (saveName) {
		gtk_file_chooser_set_current_name(chooser, saveName);
		gtk_file_chooser_set_do_overwrite_confirmation(chooser, true);
	}
	std::string path;
	if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
		if (char *name = gtk_file_chooser_get_filename(chooser)) {
			path = name;
			g_free(name);
		}
	}
	// GLFW owns the event loop after run() returns. Send GTK's window removal
	// now, including on Cancel, instead of waiting for the next GTK dialog.
	gtk_native_dialog_destroy(GTK_NATIVE_DIALOG(dialog));
	g_object_unref(dialog);
	gdk_display_flush(gdk_display_get_default());
	return path;
}

void openProjectPage() {
	g_app_info_launch_default_for_uri("https://github.com/armadillu/ofxRemoteUI", nullptr, nullptr);
}
#endif
}

# ofxRemoteUI ImGui client

This standalone desktop client uses GLFW, OpenGL 3.3, Dear ImGui, SDL2 for controllers and RtMidi for MIDI. It decodes the embedded About PNG with stb_image. No openFrameworks library build, Project Generator or CMake step is required.

## Source layout

Put the addon in `<OF>/addons/ofxRemoteUI` and run the commands below from `ImguiClient`. The OF_uricat layout with `ExternalAddons` beside `OpenFrameworks` is also detected. Both Make and Xcode accept an `OF_ROOT` override pointing at the openFrameworks checkout.

Use a populated OF checkout with `addons/ofxOsc`, `libs/openFrameworks/utils/ofThreadChannel.h` and the JSON and UTF8-CPP headers. The builds compile OF's ofxOsc sender, receiver, bundle, message and platform-specific oscpack sources directly. The private headers in `../noOFLibs/oscSupport` supply the small subset of OF utilities those sources require. The client uses OSC messages and bundles. OF parameter synchronization requires a full OF app. Preset import uses the existing `../noOFLibs/ofxXmlSettings`.

Client-only sources and the static macOS SDL2 build live in [libs](libs). The [ImGui version and local changes](libs/imgui/README.remoteui.md) are pinned there. Other applications can choose their own ImGui version.

## macOS

Install OF's macOS libraries including GLFW. Open [ofxRemoteUIClient.xcodeproj](ofxRemoteUIClient.xcodeproj) and choose **ofxRemoteUIClient Release** for a universal Intel and Apple Silicon app, or **ofxRemoteUIClient Debug** for the native architecture. Both target macOS 12 or later. You can also run the Xcode build from the terminal.

```sh
make Release
open bin/ofxRemoteUIClient.app
```

The app bundles its fonts and links [SDL2](libs/SDL2/README.md) statically. Keep the matching Release dSYM for crash reports. Signing uses Hardened Runtime and [ofxRemoteUIClient.entitlements](ofxRemoteUIClient.entitlements): sandbox off, USB and Bluetooth for controllers, network for OSC, and user-selected files for presets. Microphone and camera access are off. Hardened Runtime is required for those microphone and camera denials to take effect on this unsandboxed app. The macOS link line keeps CoreAudio only because RtMidi timestamps MIDI with `AudioGetCurrentHostTime`.

## Linux

On Ubuntu 24.04 or a similar distribution with a C++20 compiler, install the development packages and build.

```sh
sudo apt install build-essential pkg-config libglfw3-dev libsdl2-dev libgtk-3-dev libasound2-dev libgl1-mesa-dev nlohmann-json3-dev libutfcpp-dev
make -j4 Release
./bin/ofxRemoteUIClient
```

Make prefers the OF GLFW archive when present. Otherwise it uses system GLFW. The executable uses the installed SDL2, ALSA, GTK 3 and OpenGL libraries. The [AppImage script](../scripts/releases/build-appimage.sh) packages an x86-64 build.

## Windows

Run these commands in the MSYS2 **UCRT64** shell with the OF headers installed. The Makefile uses MinGW-compatible GLFW and SDL2. It adjusts the oscpack 64-bit integer typedefs for MinGW in the build directory, leaving OF untouched.

```sh
pacman -S --needed make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-glfw mingw-w64-ucrt-x86_64-SDL2
make -j4 Release
./bin/ofxRemoteUIClient.exe
```

When running outside MSYS2, put the required DLLs alongside the executable or on PATH. Check the exact names with `objdump -p bin/ofxRemoteUIClient.exe | grep 'DLL Name'`. They typically include SDL2, the GCC runtimes and GLFW when linked dynamically.

For a portable build with static archives available for SDL2, GLFW and the GCC runtimes, run `make -j4 Release STATIC=1`. This writes `bin/ofxRemoteUIClient_static.exe`. Check the imports before distributing the app.

## Running and distributing

Use `make Debug` for debug symbols. On Windows and Linux keep `bin/data/fonts` beside the executable, and include the notices in `libs/Notices.txt` and `libs/imgui/*.txt` when distributing. Settings are stored in the `ofxRemoteUIClient` directory under Application Support on macOS, the XDG configuration directory on Linux or AppData/Roaming on Windows.

Connect to a running RemoteUI server and press **Sync**. To test controller input, open **Controller Bindings**, connect a device and click a numeric parameter label. Move an axis through most of its range to learn the binding, then move it again to check that the value follows. Relearn old GLFW bindings with SDL.

**Settings → Search parameter descriptions** includes parameter descriptions in **Filter Parameters**. The choice is stored in `remoteui-imgui-client.ini`.

## Temporary slots and windows

Click an empty slot to capture the current parameters for that server. Recall a filled slot from **RemoteUI → Load Temporary Slot** or press **Cmd+1** through **Cmd+7** on macOS and **Ctrl+1** through **Ctrl+7** on Windows and Linux. Empty slots are disabled in the menu. Wait for sync to finish and turn off **Non-Stop** before recalling values.

Right-click a filled slot and choose **Update slot with current state** to replace its snapshot with all current client values, including hidden parameters. If the slot is assigned to the mixer, the next fader move uses the updated values.

The client saves the seven slots for each server IP address and port to `temporary-slots.json` in its settings folder on normal quit. It restores them at startup without applying any values. Different apps using the same IP and port share the same slots. **Delete slot** clears a saved slot on the next quit.

Open **Controller Bindings** with **Cmd+B** on macOS or **Ctrl+B** on Windows and Linux. The window menu also opens the Action Log and Server Log.

The **Stats** panel shows the frame rate, total parameters, and modified parameters. The orange dot beside the **Stats** heading indicates continuous rendering.

## Mixer

Right-click a numbered temporary slot and choose **Send to Mixer**, or drag it to either slot beside the mixer slider. **Send to Mixer** fills the left side first, then the right. When both sides are occupied, it replaces the right side. Right-click a mixer slot and choose **Remove from Mixer** to clear that side.

The seven slots and mixer share a fixed-width panel at the bottom right. The connection controls stay centered in the remaining space. Assign two different slots, wait for sync to finish, and turn off **Non-Stop** to enable the slider. It reads **Mixer** while disabled and **Remix** with the current percentage while enabled. Assigning slots leaves live values unchanged.

Drag from 0 (left slot) to 1 (right slot) to mix live values. Floats, integers and RGBA channels blend linearly, with integers and channels rounded to the nearest whole number. Strings, enums and booleans use the right slot at 0.5 and above. Each drag is one undo step. Capture an empty slot to keep a mix.

With two slots connected, right-click the fader, choose **Bind Controller**, and move a MIDI CC knob or fader, or a USB joystick axis. Move the control again to mix. The binding is saved per server as **Remix Fader** in **Controller Bindings**, where you can invert or remove it. Controller input affects the mix while the fader is enabled.

# ofxRemoteUI

OpenFrameworks addon that allows you to serve c++ variables/parameters (bool, float, int, enum, string, ofColor) on the network, so that you can modify them remotely. It uses server client architecture, where your app is the server. It communicates both ways; you can modify your project's variables from the client, but you can also pull your app's variable values from the client; this way you can track values that evolve programatically. It runs on OSC.

You can save and then load "presets", which allow you to quickly change values for a lot of your parameters quickly. You can also make "group presets" to change only the values of a subset of your parameters.

__Compile against OF master branch. If you are trying to use this
against an older version (0.9.8 or lower) you should use the commit tagged
with "OF_0.9.8". It requires ofxPoco in OF versions >0.9.8__


Watch a quick [Intro Video](http://youtu.be/F18f67d_WjU).

![imgui](screenshots/imguiClient.png "Dear Imgui Client")  
![osx](screenshots/osxClient.png "Dear Imgui Client")  
![builtIn](screenshots/builtInClient.png "Dear Imgui Client")  
![web](screenshots/webClient.png "Dear Imgui Client")  

In order of appearance in the screenshot above, Mac OS X native Client, ImGui Client (multiplatform), Built In Client (inside your OpenFrameworks app, keyboard operated only), Web Client (served from your OpenFrameworks app).

---

## Features

* Edit & Track variables remotely through UDP/OSC (bool, int, float, string, Enum, ofColor).
* Share float, int, and bool parameters through C++ getters and setters.
* Allows to save/load your variable states across app launches.
* MIDI and Joystick controller bindings. Bind any parameter to any MIDI controller knob/slider/note or HID Joystick. (OSX Client)
* Parameter values are saved in your app's data folder, in xml format.
* Allows creation/deletion of Presets, variable states that you can switch from and to quickly.
* Presets can be created globally (saving all parameter values at once), or for a subset of params (param group).
* Easily create Parameter Groups, and access them through keyboard shortcuts (OSX Client).
* Parameter Groups are automatically colorized to easily identify them.
* Realtime Filter your params by name to find things quickly (OSX Client).
* Automatic discovery of servers in the network; easily control multiple apps from one Client interface.
* Press "tab" on your OF app to see/edit your params from within your OF app. Allows you to do quick client-less edits; and also load and save Global and Group Presets.
* Event notifications in both OSX client (through growl) and on your OF app.
* You can always restore your parameters to the "previous launch" state, or to the default values.
* Log remotely - ofxRemoteUIServer allows you to log messages to you client with RUI_LOG(); which accepts printf-like formatted writing.
* ofxRemoteUI can be used outside OF in any C++ project, and in Processing thx to [@kritzikratzi](https://github.com/kritzikratzi)
* Easy to use C++ Macros hide complexity away, very easy to plug into any existing project.
* Support for native ofParameters of compatible types (int, float, bool, string ofColor, ofVec). Allows you to edit native OF ofParameter types from RemoteUI. See "example-ofParameter". *outdated!
* Control parameters from any web browser through its web gui.
* Proper multiplatform client based on the awesome [Dear ImGui](https://github.com/ocornut/imgui) (thanks to chatGPT).

## Dependencies

* ofxXmlSettings
* ofxOsc
* ofxPoco in OperFrameworks version > 0.9.8

## Available Clients

* Native OSX client, feature complete (this should be your first choice on OSX)
* ImGui client (`ImguiClient`): a standalone client with all the features of the original OSX client. The macOS build has been tested; Windows and Linux builds still need verification.
* Built in client (inside the OF app) for basic edits, saving, resetting, and global and group preset loading and saving.
* WebClient based on [dat.GUI](https://github.com/dataarts/dat.gui). Connect to OpenFrameworks through websockets (thx to [@jackosx](http://github.com/jackosx)).


## Compatibility

Works in OpenFrameworks, but also in plain C++ projects.
[@kitschpatrol](http://github.com/kitschpatrol) developed a Cinder Block based on a fork of ofxRemoteUI that also supports getter/setter bindings. [Cinder-RemoteUI](https://github.com/kitschpatrol/Cinder-RemoteUI)

There's also a feature limited version of the server for Processing, made by [@kritzikratzi](http://github.com/kirtzikratzi)! See <a href="http://superduper.org/processing/remoteUI">here</a>.

## Motivations

I know there's tons of very good UI's already, but one thing that bothers me about most of them is how by using them, your are affecting your framerates quite a lot. That's the main reason that made me build ofxRemoteUI. Being quite comfy in OSX development, I chose to make a full-featured native OSX client; although clients for other platforms could be developed as well, using the underlying ofxRemoteUIClient class.

## Details

It's OSC based, and it includes a native OSX Client. The Native OSX Client allows param colorization for better clarity, and live param filtering. It also supports the grouping of params into categories, for easy access. There's automatic keyboard shortcuts to do so.

It can also be set to store the current values when quitting the app (or whenever its convenient), so that you can carry on where you left off last time you used it. It does so by saving a file called "ofxRemoteUISettings.xml" in your data folder. It uses ofxXmlSettings to store everything.

You can also create and delete presets, which are parameter states for your app. Presets are stored with your OF app, inside an "ofxRemoteUIPresets" folder, in your data folder. This makes it easy to check in your presets with your source code. Whenever you like the current config, you can make a preset to keep it around. You can also delete presets.

ofxRemoteUI uses Macros + the singleton pattern to make it very easy to share any variable you decide to edit remotely, from any class of your project.

The OSX client also allows to copy all the current params as plain text. You can also paste them back after editing them! Thx to @kritzikratzi for this idea!

To use it outside of OpenFrameworks, you can see how the example-noOF is setup.   

-----


## How To Use

the most basic setup only requires a few calls.

	float x;
	int y;
	ofColor color;

	void setup(){

		RUI_SETUP(); //start server

		//Expose x and y vars to the server, providing a valid slider range
		RUI_SHARE_PARAM(x, 0, ofGetWidth());
		RUI_SHARE_PARAM(y, 0, ofGetHeight());

		//share the color param
		RUI_SHARE_COLOR_PARAM(color);

		//load values from XML, as they were last saved (if they were)
		RUI_LOAD_FROM_XML();
	}

Then, use any of the client options to view and edit your shared parameters.
Look into the server example to see more features. It is fairly documented.

Parameter names are unique across the server, including across groups. `shareParam()` and the `RUI_SHARE_PARAM` macros return `true` when registration succeeds. A duplicate logs an error, returns `false`, and leaves the existing parameter in place. Use `RUI_SET_PARAM_BINDING` to change an existing parameter's binding.


### Watch parameters on the server screen

In the built-in client, select a parameter and press **w** to toggle its watch; `*` marks watched parameters. In the ImGui and native macOS clients, right-click a parameter label and choose **Watch on server screen**. A star identifies watched parameters; choose the same menu item to stop watching. Use **RemoteUI → Remove All Watches** to clear the entire list. The server sends its watch list when the client syncs and when watches change. Save the current state using the normal save command to persist watches in the `.rui` file. Loading a full `.rui` file with watch metadata restores the list; older files without it leave the current list alone. Group presets do not change watches. On-screen watches require the server application to draw RemoteUI notifications.

Clients can use `setParamWatched(name, bool)` and `isParamWatched(name)`. Over OSC, `/WATC` takes a string parameter name and an int32 (1 to watch, 0 to unwatch). `/WCLR` removes all watches; `/WATL` requests the list; the server also sends `/WATL` with zero or more string arguments containing the complete list after a change or full sync. As with other RemoteUI changes, save the server state to persist it.

### Share a parameter with a getter and setter

Use `RUI_SHARE_PARAM("Display name", getter, setter, ...)` when a value lives behind a method, needs unit conversion, or requires work when it changes. Pass a getter that takes no arguments and returns the current value, then a setter that takes the new value. Use a getter that returns `float` or `int` by value and pass the slider's minimum and maximum after the setter. For `bool`, omit the range. Each form also accepts an optional background color as its last argument.

`RUI_SHARE_PARAM_WCN` also accepts a name followed by the callbacks. Use `RUI_SHARE_PARAM_DESC` to put a description between the name and the getter. The same callbacks can be passed directly to `ofxRemoteUIServer::shareParam`.

The server example stores animation speed as a multiplier and displays it as a percentage. Its resolution setter updates the renderer. Include `ofxRemoteUIServer.h` and register the bindings after `RUI_SETUP()` inside `ofApp::setup()`.

```cpp
// ofApp members are initialized to animationSpeed = 1.0f,
// circleResolution = 32, and animateCircles = true.
RUI_NEW_GROUP("GETTERS AND SETTERS");

RUI_SHARE_PARAM("Animation speed (%)",
    [this] { return animationSpeed * 100.0f; },
    [this](float percent) { animationSpeed = ofClamp(percent, 0.0f, 200.0f) / 100.0f; },
    0.0f, 200.0f);

RUI_SHARE_PARAM_DESC("Circle resolution", "Number of segments used to draw each circle.",
    [this] { return circleResolution; },
    [this](int resolution) {
        circleResolution = ofClamp(resolution, 3, 128);
        ofSetCircleResolution(circleResolution);
    },
    3, 128);

RUI_SHARE_PARAM_WCN("Animate circles",
    [this] { return animateCircles; },
    [this](bool enabled) { animateCircles = enabled; });
```

Remote edits and preset loads go through the setter when the requested value differs from the current value. The server reads the getter again after a change so it records the value actually accepted. Keep any validation your app requires in the setter. Presets save the getter's current value, and **Restore to Default Values** uses the value read when the binding was registered. If your app changes a value directly, use `RUI_PUSH_TO_CLIENT()` to sync connected clients.

Callbacks run synchronously on the thread that reads or updates the parameter. Keep captured objects alive while the parameter is shared. For an object that can go away while the server is running, call `RUI_GET_INSTANCE()->removeParamFromDB("Parameter name", true)` before destroying it. Keep getters free of side effects, and keep both callbacks short, non-throwing, and free of calls back into RemoteUI. If you use `RUI_START_THREADED()`, synchronize access to shared state and hand off renderer work to the main thread.

Run the example and open **GETTERS AND SETTERS** in your client, or press **Tab** in the app to use the built-in UI. Set **Animation speed (%)** to 50 for half speed, adjust **Circle resolution** to change how smooth the circles look, or toggle **Animate circles** to pause and resume their motion. [Server example](example-server/src/ofApp.cpp)


### Replace a binding at runtime

Use `RUI_SET_PARAM_BINDING` or `ofxRemoteUIServer::setParamBinding` to replace both callbacks on an existing float, int, or bool. This also works if the parameter was originally shared by pointer. Pass its registered name and callbacks of the same type.

```cpp
// The existing "Animation speed (%)" parameter expects a float in percent.
if (RUI_SET_PARAM_BINDING("Animation speed (%)",
        [this] { return activeScene.getSpeed() * 100.0f; },
        [this](float percent) { activeScene.setSpeed(percent / 100.0f); })) {
    RUI_PUSH_TO_CLIENT();
}
```

The new getter supplies the live value immediately. The setter runs on the next edit or reset that changes the value. The name, group, range, and original reset values are preserved. Use `RUI_PUSH_TO_CLIENT()` to send the new value to connected clients. The call returns `false` for an unknown name, a type mismatch, or an empty callback.


## Controller Bindings
The ofxRemoteUI OSX client allows to bind any midi control / joystick axis / button to any of your params. Make sure your device is connected before you launch the app. To bind a device to a parameter, do the following:

1. Click on a param name on the main Window. It will start blinking.
2. Rotate/Slide/Press your external device control (joystick, gamepad button, midi slider, knob, etc).
3. Done! You can now control that param from your external controller

You can Save/Load/Edit/Clear your midi bindings from the "MIDI Bindings" window.

MIDI Sliders/Knobs/etc can be bound to floats, ints, enums, bools and colors. For ints, floats and enums, the mapping is obvious; for bools, the lower half of a slider/knob sets the param to false, the upper half to true. For colors, the slider shifts the hue of the color parameter.

Bools can also be bound to "piano keys"; params being set to true for as long as a key is held down.

Bindings are saved when the app is quit. You can also save any particular device binding configuration into a ".midiBind" file. You can also double-click any .midiBind file form the finder to load your previously saved bindings. There is a "bindings" window that allows you to delete particular bindings. You can see what parameters are currently bound by choosing "File->Blink Bound Midi Controls".

## Dear ImGui client

This tries to mirror the original OSX client 1:1.  
  
### macOS Xcode project

The included `ImguiClient/ofxRemoteUIClient.xcodeproj` builds the client without Project Generator. Use an openFrameworks checkout with its macOS libraries installed, and clone [ofxRemoteUI](https://github.com/armadillu/ofxRemoteUI), [ofxMidi](https://github.com/armadillu/ofxMidi), and [ofxSDLController](https://github.com/armadillu/ofxSDLController) into `openFrameworks/addons` using those directory names. Open the project and build the **ofxRemoteUIClient Release** or **ofxRemoteUIClient Debug** scheme. The app is written to `ImguiClient/bin`; its data folder is bundled. SDL2 is statically linked from the included macOS library, so Homebrew SDL is not required. The project targets macOS 12.0. Release builds a universal app for Intel and Apple Silicon; Debug builds for the native architecture.

### Generated projects

For other platforms, or to generate a new project:

1. Install this addon as `openFrameworks/addons/ofxRemoteUI` and install [ofxMidi](https://github.com/danomatika/ofxMidi) as `openFrameworks/addons/ofxMidi`. 
2. Open Project Generator and select the addon's `ImguiClient` directory as the project. The included `addons.make` selects `ofxRemoteUI` and `ofxMidi`; the addon's dependencies include `ofxOsc`, `ofxPoco` and `ofxXmlSettings`. The included `config.make` points Project Generator at the client-only Dear ImGui sources in `../libs/imgui`.
3. Generate the project for your platform, then open and build the generated project. Keep `ImguiClient/bin/data/fonts` with the application so it can load its fonts. For a generated Xcode project, add a Run Script build phase before Compile Sources that runs `"$SRCROOT/update-build-commit.sh"` and disable dependency analysis for that phase. This embeds the addon Git commit shown in About; Make builds refresh it automatically. Builds without Git metadata show `unknown`.
4. On macOS, retain the provided `openFrameworks-Info.plist` when generating the Xcode project (or restore it afterward) for Retina support and Finder's `.rui` Open With entry. 

The generated build should compile the Dear ImGui core, `imgui_demo.cpp` (used by the style editor), and the GLFW and OpenGL3 backends from `libs/imgui`. These sources are excluded from ordinary `ofxRemoteUI` addon builds to avoid conflicts with an application's own ImGui version. A standalone macOS distribution must also include the data folder; Project Generator's default app build does not bundle it automatically.

When the disconnected client regains focus, it tries the last server that successfully connected. The client remembers that server across launches and leaves any connection attempt already in progress running.

Press **Cmd+F** on macOS or **Ctrl+F** on Linux to focus **Filter Parameters**.

Right-click a group header and choose **Restore group parameter values** to restore its parameters to their values from the first sync or last acknowledged save. This includes parameters hidden by the filter.

### Float timelines

Right-click a float parameter's name and choose **Edit Timeline**. Create a curve from the current value or import a timeline JSON file. Double-click empty graph space to add a Bézier keyframe with linked handles. Drag a box in empty space or Shift-click keyframes to select several, then drag a selected keyframe to move the selection together. Use **Interpolation** to set the type for all selected keyframes. Press **Delete** to remove the selected keyframes. A timeline needs at least one keyframe. Squares indicate **Hold**, diamonds indicate **Linear**, and circles indicate **Bézier**. Hold keeps its value until the next keyframe. Bézier keyframes have incoming and outgoing handles. The handles share a tangent by default, so the curve flows continuously through the keyframe. Clear **Link handles** to adjust the two sides independently. Drag the playhead to preview the curve locally.

**Play** starts at the playhead. Press **Space** in the focused editor to play or pause. Enable **Loop** to repeat at the end of the duration. The miniature curve next to the parameter name includes a play/pause button and shows the current playhead. Pausing leaves the last value in place and returns control to the slider and its controller bindings. Play resumes from the paused position. After a one-shot play reaches the end, Play starts from the beginning again. Playback continues when the editor closes and stops on disconnect.

Use the **Timeline** menu to control all timelines on the connected server. **Play All** resumes paused timelines and starts idle ones. **Pause All** freezes their playheads. **Restart All** starts every timeline from the beginning together. The shortcuts are **Cmd+Option+P**, **Cmd+Option+U**, and **Cmd+Option+R** on macOS, and **Ctrl+Alt+P**, **Ctrl+Alt+U**, and **Ctrl+Alt+R** on Linux.

Timelines autosave in `float-timelines.json` in the client settings directory, keyed by server host and port and the exact parameter name. Playback starts stopped on launch. Use **Export** and **Import** to move a curve to another float or another client.

### Editing and temporary slots

In Settings, enable **Show color parameters as HSVA** to display color parameter channels as hue, saturation, value and alpha. Disable it to display RGBA. Use **Save preferences** to retain the choice across launches.

Connect with the button or Cmd+K on macOS and Ctrl+K elsewhere. Both use the current Host and Port fields. Filtering temporarily reveals matches in collapsed groups. Matching a group title shows its entire group. Clear the filter to restore the previous layout. String edits apply on Enter, Tab or clicking away.

The **Stats** panel shows the frame rate, total parameters, and how many values differ from the first sync or the last acknowledged **Save Current Values to Server**. The modified count includes changes received from the server. Saving a named preset or capturing a slot leaves this baseline intact.

The seven cells above the mixer hold snapshots for each server IP address and port. Click an empty cell to capture all current client values, including hidden parameters. Use **Sync** first if the server may have changed independently. Click a numbered cell to recall it. Right-click a numbered cell and choose **Copy all parameters as text** to copy its saved values without recalling them. The text works with **Paste Parameter Values**. Choose **Delete slot** to clear the cell. Turn off **Non-Stop** before recalling. The activity log reports how many changes were sent and how many entries were skipped because parameters disappeared or became incompatible.

Right-click a numbered cell and choose **Update slot with current state** to replace its snapshot with all current client values, including hidden parameters. This keeps the slot assigned to the mixer and updates the values used by the next fader move.

On normal quit the client saves slot captures, updates and deletions to `temporary-slots.json` in the client settings folder. It restores slots at startup without applying values to the server. Apps using the same IP and port share the same slots. Connecting by hostname or by its resolved IP brings up the same slots. Watches, bindings and server preset files are unaffected.

### Mixer

Right-click a numbered temporary slot and choose **Send to Mixer**, or drag it to either slot beside the mixer slider. The menu fills the left side first, then the right. When both sides are occupied, it replaces the right side. Drop onto a specific side to replace it, or drag an assigned slot to the other occupied side to swap them. Right-click a mixer slot and choose **Remove from Mixer** to clear that side. Deleting a numbered slot clears any mixer assignment, and reconnecting clears both sides.

The mixer is always visible below the temporary slots. Assign two different slots, turn off **Non-Stop**, and wait for sync to finish to enable the slider. It reads **Mixer** while disabled and **Remix** with the current percentage while enabled. Assigning slots leaves the server untouched.

The fader mixes live values from the left slot at 0 to the right slot at 1. Floats, integers and RGBA channels interpolate linearly. Integers and color channels round to the nearest whole number. Strings, enums and booleans use the left value below 0.5 and the right value at or above 0.5. The client includes hidden parameters, skips missing or incompatible values and reports the counts in the Action Log. Each drag is one undo step. Capture the result in an empty slot to keep it. The original slots stay intact.

To control the fader externally, connect two slots, right-click the fader, choose **Bind Controller**, and move a MIDI CC control or a USB joystick axis. Move the control again to mix. Notes and buttons are ignored. The binding is saved per server and follows the selected pair. Use **Controller Bindings** to find **Remix Fader**, invert its range or remove it. Controller input affects the mix while the fader is enabled. A mouse drag takes priority over controller input.

### Undo and redo

Use **Cmd+Z** to undo and **Cmd+Shift+Z** to redo on macOS, or **Ctrl+Z** and **Ctrl+Shift+Z** elsewhere. Both actions are in the RemoteUI menu. Finish editing text and turn off **Non-Stop** before using parameter history.

Right-click a parameter label and choose **Undo this parameter** or **Redo this parameter** to step through its changes without touching other parameters. These actions share the global history. For example, undoing just Gain from a preset leaves the other preset changes available to global Undo. Global Redo can also reapply the individual Gain change.

The client remembers up to 64 edits. A drag, clipboard paste, preset load, slot recall or restore counts as one step. History resets on disconnect or reconnect, even for the same server. Controller input and routine syncs do not add steps.

Undo and redo send ordinary parameter changes. They leave files, watches, bindings and slot contents alone. If a value no longer matches the expected state in the client, the client skips that parameter and reports the count in the Action Log. Use **Sync** first if values may have changed independently. A preset or restore step uses the differences observed at the next full sync, so simultaneous server changes can be included.

### Joystick input

The ImGui client's **Controller Bindings** window shows the detected joysticks. Builds with SDL support also offer a **Joystick backend** selector. SDL is the default for new setups. Existing GLFW joystick bindings keep GLFW as their default until you choose a backend. The two backends can assign different numbers to physical controls, so switch back to the original backend to use those bindings, or learn them again under the new backend.

To try a controller, connect it before or after launching the client and confirm it appears in **Controller Bindings**. Connect to a RemoteUI server and click a numeric parameter label to learn an axis, or click a Boolean parameter label to learn a button. Move the axis most of its travel or press the button, then use the same control again to check that the parameter responds.

For a generated standalone client, add `ofxSDLController` to the project, install SDL2 for the target architecture, and define `OFX_REMOTEUI_USE_SDL` for the whole client target. The workspace's `Projects/ofxRemoteUIClient` Xcode and Make builds already enable the addon. On macOS they use the static SDL2 library and headers in `ImguiClient/vendor/SDL2`, so the app does not need a Homebrew SDL runtime. The Xcode Release configuration builds a universal app for Intel and Apple Silicon; Debug builds for the native architecture. See [the SDL2 README](ImguiClient/vendor/SDL2/README.md) for its version, build details and instructions for separately generated macOS clients. On Debian/Ubuntu, install `libsdl2-dev` for the Make build; that build needs the linked SDL runtime at launch.


## Web-based Interface

The web client allows you to control the parameters of your OpenFrameworks app from a web browser. It does so by connecting your web browser to your OF app through websockets; it uses ofxPoco to handle the connection.

ofxRemoteUIServer creates a minimal webserver that hosts a single-file HTML + JS + CSS gzipped package that your browser will interpret. You don't need to provide additional files.

You can quickly load up the web GUI interface by getting into the built-in client (press 'tab' from the OF app), and from there press 'c' (for client). This will launch a web browser and load the web gui for you.

The web interface is developed in a separate repository [ofxRemoteUI-Web](https://github.com/armadillu/ofxRemoteUI-Web). The whole interface is packaged in the [RUIWebBinary.cpp](https://github.com/armadillu/ofxRemoteUI/blob/master/src/RUIWebBinary.cpp) file, so if you want to modify / tweak the interface, go to the [ofxRemoteUI-Web](https://github.com/jackosx/ofxRemoteUI-Web) repo and create a new build of that file and drop it into the ofxRemoteUI src folder (replacing the old one).

The web client has completely been developed by [@jackosx](http://github.com/jackosx), with some quality-of-life tweaks by [@armadillu](http://github.com/armadillu).

Note that this interface is not very tested. Don't use several clients at the same time, only one will be allowed to connect. Web client connection/disconnection doesnt seem very realiable at the moment, but should be ok for a quick edit. You can completely disable the web interface by defining the preprocessor macro "NO_RUI_WEB_INTERFACE" in your project. 


## Slider release events

The ImGui client sends an optional release notification when a mouse drag of a numeric slider ends. In a server callback or `RUI_GET_OF_EVENT()` listener, handle `CLIENT_RELEASED_SLIDER`; `paramName` identifies the parameter and `param` holds its last received value. Applications can use this to implement a spring-centered control, for example by restoring its value and pushing the change to the client after the callback. Ordinary sliders retain their values. Keyboard, MIDI, web, native macOS and built-in client interactions do not currently send this event.

Peers advertise support with the optional `SLDR` string in `/HELO`; the ImGui client sends `/SLDR` with the parameter name as one OSC string only to servers that advertise it. The message carries no value and is delivered over OSC, so it is not guaranteed to arrive. Applications that need stronger delivery guarantees should provide a recovery mechanism.

## OSC Query and Vezér

On macOS, ofxRemoteUI can advertise an OSC Query server so applications such as [Vezér](https://imimot.com/blog/vezer-1-7-released/) can discover the parameters shared by your app and create OSC tracks for them. The server publishes a JSON description of the current parameters, grouped as in RemoteUI, including their OSC addresses, types and available ranges. It supports floats, integers, enums, booleans, colors and strings. The exact track types supported depend on the client.

OSC Query is optional and disabled by default. To enable it, add `RUI_ENABLE_QUERYSERVER=1` to your **application target's** preprocessor definitions.

This feature currently requires an openFrameworks macOS build, ofxPoco, and `OscQueryServerMgr.cpp` in the target's compiled sources. `RUI_SETUP()` starts it automatically; register the parameters you want to expose using the usual `RUI_SHARE_PARAM` and related macros. There is no separate setup call. For example:

```cpp
// ofApp.h: float brightness = 0.5f;
// ofApp.cpp:
void ofApp::setup() {
    RUI_SETUP(10000); // OSC control port
    RUI_NEW_GROUP("LIGHTS");
    RUI_SHARE_PARAM(brightness, 0.0f, 1.0f);
}
```

The query server runs an HTTP server on a port selected at startup in the range 25000–25999 and advertises it through Bonjour as `_oscjson._tcp.`. The query service describes parameters; control messages still need to be sent over OSC to the app's OSC port. 

To use it with Vezér 1.7 or later:

1. Build and run the macOS app with the macro enabled and its parameters registered. Run Vezér on the same Mac or on the same local network.
2. In a Vezér composition, open the **Add Track** menu or right-click the timeline, then select the advertised ofxRemoteUI query server. Its name includes the app, computer and OSC port.
3. In the OSC Address-space window, browse or search the parameters and double-click one to create a track. Vezér uses the published type and range when creating the track.
4. Make sure Vezér's OSC output destination points to the app's IP address and RemoteUI **OSC control port** (10000 in the example), then add keyframes and play the composition. For a float called `brightness`, the advertised OSC address is `/SEND/FLT/brightness`.

See [Vezér's OSC Query Server documentation](https://imimot.com/help/vezer/osc-track-extras/osc-query-server-support) for its interface. 


## Random Notes

**"Restore to initial XML Values"** sets alls params to whatever values they had at server app launch.  
**"Restore to Default Values"** restores the values recorded when the parameters were shared.

Enums must be consecutive so that each enum item is +1 the previous one for them to work. This is usually the default c++ behavior if you don't set specific values when defining your enums. Break this rule and you will get crashes.

When loading a preset, it might be that the preset doesn't specify values for all your current params (because it was created when that param didn't exist). If so, the params whose values haven't been modified by the preset will show a small warning sign for a few seconds, so that you are aware.

Automatic discovery relies on each server advertising itself (its hostname, app name and port) on port 25748 over OSC.

There is a setting in the OSX client that allows for it to automatically connect to a server app when it launches in the local network, or only on your local computer. Look into the OSX Client preferences window.

RUI_SETUP() assigns a random port the first time the app is launched, and it uses that same port on successive launches. You can also manually specify a port by supplying it RUI_SETUP(10000);

ofxRemoteUIServer listens for the keyDown event, and if "tab" is pressed, it displays a built-in client with some basic features. You can interact with the built-in client using arrow keys, return, and some other keystrokes depending on the context. Read the on-screen help at the bottom. Press **[** or **]** to adjust column width. With a global or group preset selected, press **Delete** and confirm its name to delete it.

Add ofxDearImGui to your desktop openFrameworks target to enable the optional ImGui built-in client. With its header on the include path, **Shift+Tab** (or Shift plus your configured interface key) opens or hides the ImGui window. The window's close button also hides it. **Tab** toggles the keyboard overlay when the ImGui window is closed. The ImGui window edits the app's shared values directly and uses the same global and group preset files as the keyboard overlay. Press **Cmd+F** on macOS or **Ctrl+F** on Linux to focus the parameter filter. Widen the window to show more columns. Groups stay together as the layout reflows. Press **+** or **−** to scale the interface. Use **Settings** in the bottom row to adjust UI scale, column width, scroll wheel gain, and RGBA or HSVA color channels. ImGui saves these preferences and restores them next time. Use the preset dropdown to load, **+** to save, and **−** to delete the selected preset. Hover a parameter label for details or right-click it to restore its launch value or undo its last edit.

The bottom row toggles all groups, saves current values to the default RemoteUI XML, and has seven temporary slots. Click an empty slot to capture current values. Click a filled slot to restore it, or right-click it to clear it. Slots last until the app closes.

Use a GLFW window with OpenGL 3.2 or newer. The client joins your app's ImGui frame when a context already exists, or starts its own when you first open it. Dock the panel at an edge of the app’s ImGui dockspace. In a decorated window, drag the title bar beyond the host’s edge to detach it as a native palette on backends with viewport support. The panel stays inside the host in fullscreen and borderless modes. To use the standalone client's font in the built-in window, copy `ImguiClient/bin/data/fonts/Rubik-Regular.ttf` into your app's `bin/data/fonts`. If your app owns the ImGui context, set Rubik as its default font with ofxDearImGui. Add `Rubik-Bold.ttf` to the same folder for the group headings.

In the keyboard overlay, press **+** or **−** to resize the text and **N** to toggle on-screen notifications. RemoteUI saves both preferences at app exit and loads them at startup from `bin/data/configs/ofxRemoteUIOverlaySettings.json`. If the app sets a directory with `RUI_SET_CONFIGS_DIR`, RemoteUI uses that directory.

Set the base scale for the keyboard overlay, for example to match a Retina display, with:
```
RUI_GET_INSTANCE()->setBuiltInUiScale(scale);
```

You can set the built-in UI to be drawn using [ofxFontStash](https://github.com/armadillu/ofxFontStash) by adding it to your project, and defining USE_OFX_FONTSTASH in your project's PreProcessor Macros. This allows you to use any font to draw the built-in client ui by calling, instead of the default OF bitmap font.
```
RUI_GET_INSTANCE()->drawUiWithFontStash("myFont.ttf");
```

The same thing applies to [ofxFontStash2](https://github.com/armadillu/ofxFontStash2).

To render the built-in UI and on-screen notifications with ofxSlug, add the addon to your project and define `USE_OFX_SLUG` for the whole target. Use C++20 or newer and a programmable desktop OpenGL 3.3+ renderer. After creating the window, select a font from your data directory. A monospaced font keeps the overlay's columns and indicators aligned.

```cpp
RUI_GET_INSTANCE()->drawUiWithSlug("myFont.ttf", 15.0f);
```


## XML FILE FORMAT

Commits before the Git Tag "LastCommitWithXMLv1" use the original file format for XML files. Commits after that tag, will automatically save in the new format (v2), but will also parse files with the old format. You can also save files in the old format by pressing "E" (for export) from the built in client, either globally or on a per-group basis.

The new file format is proper XML with a root node, it's more human readable, it keeps params listed in the same order they are added in so its easier to read changes on versioning systems, and it has comments showing the group they belong to.

![g](screenshots/xml.png)

## LICENSE and ATTRIBUTIONS

ofxRemoteUI is made available under the [MIT](http://opensource.org/licenses/MIT) license.

The ImGui client includes [Dear ImGui](https://github.com/ocornut/imgui), created by Omar Cornut and contributors. Thank you to Omar and everyone who contributes to Dear ImGui! It is distributed under the MIT license; its copyright and permission notice is included in [libs/imgui/LICENSE.txt](libs/imgui/LICENSE.txt). When distributing the client, include that notice with the distribution.

The ImGui client uses the [Rubik font](https://github.com/googlefonts/rubik), by the Rubik Project Authors, under the SIL Open Font License 1.1. The font license is included in [ImguiClient/bin/data/fonts/OFL-Rubik.txt](ImguiClient/bin/data/fonts/OFL-Rubik.txt).

The OSX Client's HID capabilities come mostly from [@jotapeh](https://github.com/jotapeh/MacJoystickHIDTest).

ofxRemoteUI bundles ofxXmlSettings and ofxOSC from [OpenFrameworks](http://openframeworks.cc) to allow non-OF C++ projects to use ofxRemoteUI.

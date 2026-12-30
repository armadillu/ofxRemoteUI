//
//  ofxRemoteUI.h
//  emptyExample
//
//  Created by Oriol Ferrer Mesià on 09/01/13.
//
//

#ifndef _ofxRemoteUIServer__
#define _ofxRemoteUIServer__

#include <array>
#include <atomic>
#include <unordered_set>


// you will need to add this to your "Header Search Path" for ofxOsc to compile
// ../../../addons/ofxOsc/libs ../../../addons/ofxOsc/libs/oscpack ../../../addons/ofxOsc/libs/oscpack/src ../../../addons/ofxOsc/libs/oscpack/src/ip ../../../addons/ofxOsc/libs/oscpack/src/ip/posix ../../../addons/ofxOsc/libs/oscpack/src/ip/win32 ../../../addons/ofxOsc/libs/oscpack/src/osc ../../../addons/ofxOsc/src
#include "ofxOsc.h"
#include "ofxXmlSettings.h"
#include "ofxRemoteUI.h"
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>
#include "ofxRemoteUIServerMacros.h"
#if defined( OF_AVAILABLE )
	#ifdef TARGET_OSX
		#ifdef RUI_ENABLE_QUERYSERVER
			#include "OscQueryServerMgr.h"
		#endif
	#endif
#endif


// ofxTimeMeasurements /////////////////////////////////////////////////////////////////////////////

#if defined(__has_include)
	#if __has_include("ofxTimeMeasurements.h")
		#ifndef USE_OFX_TIME_MEASUREMENTS
			#define USE_OFX_TIME_MEASUREMENTS
		#endif
	#endif
#endif

#ifdef USE_OFX_TIME_MEASUREMENTS
	#include "ofxTimeMeasurements.h"
#endif

////////////////////////////////////////////////////////////////////////////////////////////////////

#ifdef OF_AVAILABLE
#include "ofxRemoteUIBuiltInClient.h"

#if defined(__has_include) && !defined(TARGET_OF_IOS) && !defined(TARGET_ANDROID)
	#if __has_include("ofxDearImGui.h")
		#define RUI_HAS_BUILT_IN_IMGUI
		#include "ofxDearImGui.h"
		#include "ofxRemoteUIImGuiSearch.h"
	#endif
#endif
#endif

#define BG_COLOR_ALPHA			55

#ifndef NO_RUI_WEB_INTERFACE
    #include "ofxRemoteUIWebServer.h"
	#include "Poco/Net/HTTPServer.h"
	#include "Poco/Net/WebSocket.h"
#endif


class ofxRemoteUIServer: public ofxRemoteUI
#ifdef OF_AVAILABLE
, ofThread /*if within OF, we want to be able to run threaded*/
#endif
{

friend class OscQueryServerMgr;

public:

	static ofxRemoteUIServer* instance();

	void setup(int port = -1, float updateInterval = 0.1/*sec*/);

	//You shouldnt need to call any of these directly. Use the Macros supplied in a separate header file instead.
	void update(float dt);
	#ifdef OF_AVAILABLE
	void draw(int x = 20, int y = ofGetHeight() - 20); //x and y of where the notifications will get draw
	#else
	void draw(int x = 20, int y = 0); //x and y of where the notifications will get draw
	#endif
	void close();

	vector<std::string> loadFromXML(std::string fileName); //returns list of param names in current setup but not set in XML

	void saveToXML(const std::string &fileName, bool oldFormat = false); //save the whole list of params to an xml
	void saveGroupToXML(std::string fileName, const std::string &groupName, bool oldFormat = false); //save only a subset of params into xml

	bool shareParam(const std::string &paramName, float* param, float min, float max, ofColor bgColor = ofColor(0,0,0,0) );
	bool shareParam(const std::string &paramName, bool* param, ofColor bgColor = ofColor(0,0,0,0), int nothing = 0 ); //"nothing" args are just to match other methods
	bool shareParam(const std::string &paramName, int* param, int min, int max, ofColor bgColor = ofColor(0,0,0,0) );
	bool shareParam(std::string paramName, std::string* param, ofColor bgColor = ofColor(0,0,0,0), int nothing = 0 ); //"nothing" args are just to match other methods
	bool shareParam(const std::string &paramName, int* param, int min, int max, const vector<std::string> &names, ofColor c = ofColor(0,0,0,0)); //enum!
	bool shareParam(const std::string &paramName, int* param, int min, int max, std::string* names, ofColor c = ofColor(0,0,0,0)); //enum with old school string array
	bool shareParam(const std::string &paramName, unsigned char* param, ofColor bgColor = ofColor(0,0,0,0), int nothing = 0 );	//ofColor

	// Bind a float or int getter and setter. The getter's return type determines the parameter type.
	// Callbacks run synchronously on the reading or updating thread. Keep their captures valid
	// while the parameter is shared, and avoid throwing or reentering the server.
	template<typename Getter, typename Setter>
	bool shareParam(const std::string &name, Getter getter, Setter setter,
					decltype(getter()) min, decltype(getter()) max, ofColor bgColor = ofColor(0,0,0,0)){
		using Value = decltype(getter());
		return shareBoundParam(name, std::function<Value()>(getter), std::function<void(Value)>(setter), min, max, bgColor);
	}
	bool shareParam(const std::string &paramName, std::function<bool()> getter, std::function<void(bool)> setter,
					ofColor bgColor = ofColor(0,0,0,0));

	// Replace an existing float, int or bool binding. The new getter supplies the live value.
	// Returns false for an unknown name, a type mismatch, or an empty getter or setter.
	template<typename Getter, typename Setter>
	bool setParamBinding(const std::string &name, Getter getter, Setter setter){
		using Value = decltype(getter());
		return setParamBindingImpl(name, std::function<Value()>(std::move(getter)),
								   std::function<void(Value)>(std::move(setter)));
	}

	// Dispatch the sharing macros to the existing pointer or callback overloads.
	template<typename Value, typename... Args, typename std::enable_if<!std::is_function<Value>::value, int>::type = 0>
	auto shareParamFromMacro(const std::string &name, Value &value, Args&&... args)
		-> decltype(shareParam(name, &value, std::forward<Args>(args)...)){
		return shareParam(name, &value, std::forward<Args>(args)...);
	}

	template<typename Getter, typename Setter, typename... Args>
	auto shareParamFromMacro(const std::string &name, Getter &&getter, Setter &&setter, Args&&... args)
		-> decltype(getter(), shareParam(name, std::forward<Getter>(getter), std::forward<Setter>(setter), std::forward<Args>(args)...)){
		return shareParam(name, std::forward<Getter>(getter), std::forward<Setter>(setter), std::forward<Args>(args)...);
	}

	template<typename Getter, typename Setter, typename... Args>
	auto shareParamFromMacro(const std::string &, const std::string &name, Getter &&getter, Setter &&setter, Args&&... args)
		-> decltype(getter(), shareParam(name, std::forward<Getter>(getter), std::forward<Setter>(setter), std::forward<Args>(args)...)){
		return shareParam(name, std::forward<Getter>(getter), std::forward<Setter>(setter), std::forward<Args>(args)...);
	}

	void addSpacer(const std::string &name);

	void setParamGroup(std::string g);		//set for all the upcoming params

	void setDescriptionForLastAddedParam(const string & description); //add a description to the last shared added param

	void setNewParamColor(int num); //randomly sets a new param color for all upcoming params
	void setNewParamColorVariation(bool dontChangeVariation = false); //set a slight change to the new param, inside the same group hue
	void unsetParamColor();  //back to un-colored params (shows alternating rows on OSX client)

	//get notified when a client changes something remotelly
	void setCallback( void (*callb)(RemoteUIServerCallBackArg) );
	//if you want to get notified when a param changes, implement a callback method like this:
	//
	//	void serverCallback(RemoteUIServerCallBackArg arg){
	//		switch (arg.action) {
	//			case CLIENT_CONNECTED: break;
	//			case CLIENT_DISCONNECTED: break;
	//			case CLIENT_UPDATED_PARAM:
	//				arg.param.print();
	//				break;
	//			...
	//			default:break;
	//		}
	//	}
	

	void setEnabled(bool enabled_){enabled = enabled_;};
	bool getSaveToXMLOnExit(){ return saveToXmlOnExit; }
	void setSaveToXMLOnExit(bool save){saveToXmlOnExit = save;};
	void setDrawsNotificationsAutomaticallly(bool draw){drawNotifications = draw;}
	void setShowUIDuringEdits(bool s){showUIduringEdits = s;} 
	void setNetworkInterface(const std::string & iface){userSuppliedNetInterface = iface;}
	void pushParamsToClient(); //pushes all param values to client, updating its UI
	void sendLogToClient(const char* format, ...);
	void sendLogToClient(const std::string & message);
    void sendMessage(const ofxOscMessage & m);
	void setClearXMLonSave(bool clear){clearXmlOnSaving = clear;} //this only affects xml v1 - not relevant nowadays
	void setDirectoryPrefix(const std::string & _directoryPrefix); // set the optional directory prefix

	void removeParamFromDB(const std::string & paramName, bool permanently = false);	//useful for params its value is kinda set and will not change,
												//to load from xml and then remove from the list to
												//avoid crowding the UI too much

	void removeAllParams();

	//param ignore list - use this if you want to load presets but want to ignore certain
	//params that are defined in those presets (ie a "debug" or similar param)
	void addParamToPresetLoadIgnoreList(const std::string & param);
	void removeParamFromPresetLoadIgnoreList(const std::string & param);
	bool paramIsInPresetLoadIgnoreList(const std::string & param);
	void clearParamToPresetLoadIgnoreList();

	void watchParamOnScreen(const std::string& paramName);
	void removeParamWatch(const std::string& paramName);
	void removeAllParamWatches();
	void sendWatchList();

	void setShowInterfaceKey(char key){showInterfaceKey = key;};
	void setAutomaticBackupsEnabled(bool enabled){autoBackups = enabled;}
	void setAutoDraw(bool d){autoDraw = d;};
	bool getAutoDraw(){return autoDraw;}

	void setShouldBroadcastServerAddress(bool shouldBroadcast);
	bool getShouldBroadcastServerAddress();

	void setLoadFromXmlClampsToValidRange(bool clamp){ loadFromXmlClampsToValidRange = clamp;}

	// Font render configs ///////

	void drawUiWithBitmapFont();
	#ifdef USE_OFX_FONTSTASH
	void drawUiWithFontStash(const std::string &fontPath, float fontSize = 15 /*good with veraMono*/ );
	ofxFontStash & getFont(){return builtInClient.getFont();}
	#endif

	#if defined(USE_OFX_FONTSTASH2)
	void drawUiWithFontStash2(const std::string &fontPath, float fontSize = 15.0f /*good with VeraMonoBold*/);
	ofxFontStash2::Fonts & getFont2(){return builtInClient.getFont2();}
	#endif
	#ifdef USE_OFX_SLUG
	void drawUiWithSlug(const std::string &fontPath, float fontSize = 15.0f);
	ofxSlug & getSlugFont(){return builtInClient.getSlugFont();}
	#endif

	bool builtInClientIsVisible(){return showUI;}
	
	//get host info
	std::string getComputerIP(){return computerIP;}
	std::string getComputerName(){return computerName;}
	std::string getBinaryName(){return binaryName;}

	///to load a preset from disk, supply a string "myPresetName" - not the missing file extension
	///if you want to load a local preset, supply a string like "MyGroup/myLocalPreset"
	void loadPresetNamed(const std::string &presetName);
    
#ifdef OF_AVAILABLE
	void toggleBuiltInClientUI(); //show hide the "built in client" GUI screen
	void setUiColumnWidth(int w);
	void setBuiltInUiScale(float s);
	void setCustomScreenHeight(int h);
	void setCustomScreenWidth(int w);
	void setCustomDrawPos(int x, int y);

	void setNotificationScreenTime(float t){onScreenNotifications.setNotificationScreenTime(t);}
	void setLogNotificationScreenTime(float t){onScreenNotifications.setLogNotificationScreenTime(t);}

	//of style event/callback
	ofEvent<RemoteUIServerCallBackArg> clientAction;

	void startInBackgroundThread();
	/*	Calling this will run the server in a background thread.
	 all param changes will run in a separate thread, this might cause issues with your app
	 as parameters can be changed at any time! so be aware; especially with strings, you might get crashes.
	 This can be useful in situation where your main thread is blocked for seconds, or your app runs
	 at a very low framerate. In those situations, the server doesnt get updated often enough,
	 and you might get disconnected. Using a background thread means you can still control your params
	 as the main thread is blocked, but it also means the changes are not synced with the main thread. Also, the
	 callback method will be called from a background thread, so keep it in mind. (no GL calls in there!)
	 */
#endif

	//These are used to monitor on screen any value you need; similar to watchParam
	//WARNING - make sure the pointer you provide is VALID during the whole program duration
	//or you will crash!
	void addVariableWatch(const std::string & varName, float* varPtr, ofColor c = ofColor(0,0,0,0));
	void addVariableWatch(const std::string & varName, int* varPtr, ofColor c = ofColor(0,0,0,0));
	void addVariableWatch(const std::string & varName, bool* varPtr, ofColor c = ofColor(0,0,0,0));
	//void removeVariableWatch(const std::string &varName);

	//enumerate available presets
	std::vector<std::string>	getAvailablePresets(bool onlyGlobal = false); //all, including group presets! group presets have group/presetName name pattern
	std::vector<std::string>	getAvailablePresetsForGroup(const std::string &group);

#ifndef NO_RUI_WEB_INTERFACE
	struct WebSocketState{
		int wsPort;
		bool setup = false;
		std::atomic<bool> connected{false};
		std::mutex connectionMutex;
		std::deque<ofxOscMessage> messages; //messages we got
		std::mutex wsMutex;
		Poco::Net::WebSocket * ws = nullptr;
		std::vector<string> pendingMessages; //messages to send back through the WS
	};
#endif
    
protected:

	ofxRemoteUIServer(); // use ofxRemoteUIServer::instance() instead! Use the MACROS defined above!
	~ofxRemoteUIServer();

	struct XmlCounter{ //used to hold xml save counts when saving to xml
		XmlCounter(){ numFloats = numInts = numStrings = numBools = numEnums = numColors = 0; }
		int numFloats, numInts, numStrings, numBools, numEnums, numColors;
	};

	std::vector<std::string> loadFromXMLv1(const std::string &fileName); //returns list of param names in current setup but not set in XML
	#ifdef OF_AVAILABLE
	std::vector<std::string> loadFromXMLv2(const std::string &fileName); //returns list of param names in current setup but not set in XML
	#endif

	void			saveToXMLv1(std::string fileName); //save the whole list of params to an xml
	#ifdef OF_AVAILABLE
	void			saveToXMLv2(std::string fileName, const std::string &group); //save the whole list of params to an xml
	#endif

	void			saveGroupToXMLv1(const std::string &fileName, const std::string &groupName); //save only a subset of params into xml

	void			onShowParamUpdateNotification(ScreenNotifArg& a);

	void			restoreAllParamsToInitialXML();
	void			restoreAllParamsToDefaultValues();
	void			connect(const std::string &address, int port);
	void			setColorForParam(RemoteUIParam &p, ofColor c);

	void			deletePreset(const std::string &name, const std::string &group=""); //if group is not "", then this is a global preset. otherwise its a group preset
	void			updateServer(float dt);
	void			handleBroadcast();
	void			(*callBack)(RemoteUIServerCallBackArg);
	void			threadedFunction();

	void			saveParamToXmlSettings(const RemoteUIParam & p, const std::string &key, ofxXmlSettings & s, XmlCounter & counter);
	#ifdef OF_AVAILABLE
	void			saveParamToXmlSettings(const RemoteUIParam & p, const std::string & key, pugi::xml_node & s, int index, bool active);
	#endif
	void			saveSettingsBackup();

	bool shareBoundParam(const std::string &name, std::function<float()> getter, std::function<void(float)> setter,
						 float min, float max, ofColor color);
	bool shareBoundParam(const std::string &name, std::function<int()> getter, std::function<void(int)> setter,
						 int min, int max, ofColor color);
	bool registerBoundParam(const std::string &name, RemoteUIParam &p, ofColor color);
	bool setParamBindingImpl(const std::string &name, const std::function<float()> &getter, const std::function<void(float)> &setter);
	bool setParamBindingImpl(const std::string &name, const std::function<int()> &getter, const std::function<void(int)> &setter);
	bool setParamBindingImpl(const std::string &name, const std::function<bool()> &getter, const std::function<void(bool)> &setter);
	template<typename Value>
	bool replaceParamBinding(const std::string &name, RemoteUIParamType type, Value RemoteUIParam::*value,
							 Value* RemoteUIParam::*address, const std::function<Value()> &getter,
							 const std::function<void(Value)> &setter);

	bool			addParamToDB(RemoteUIParam p, const std::string &thisParamName);
	void 			recreateOrderedKeysWithoutParam(const string & removedParam);

	std::string 			getFinalPath(const std::string &);

	std::vector<ofColor> colorTables;
	int					colorTableIndex;
	bool					colorSet; //if user called setParamColor()

	ofColor				paramColor;					//a master hue for the current group
	ofColor				paramColorCurrentVariation; //a small hue change from the master hue for the current group
	int					newColorInGroupCounter;

	std::string			upcomingGroup;
	ofxOscSender			broadcastSender;
	float				broadcastTime;
	int					broadcastCount;
	bool					portIsSet;

	std::string			computerName;
	std::string			binaryName;
	std::string			computerIP;

	std::string			directoryPrefix; // the optional directory prefix where we should store data

	string				lastAddedParam;

	bool			doBroadcast; //controls if the server advertises itself - controled by internal logic
	bool			userBroadcastPreference = true; //does the user want broadcast ON? - control by user API
	bool			drawNotifications;

	bool			loadedFromXML; //we start with loadedFromXML=false; once loadXML is called, this becomes true
	bool			saveToXmlOnExit;

	bool			threadedUpdate;
	bool			showUI; //displays all params on screen
	bool			showUIduringEdits;
	bool			clearXmlOnSaving;  //if false, allows you to keep defaults for old params that you are not sharing anymore
	bool			loadFromXmlClampsToValidRange = true; //when you load from xml, params are clamped to the supplied min-max range

	char			showInterfaceKey;

	bool			enabled;
	bool			autoBackups;

	bool			autoDraw;

	std::vector<std::string> paramsToWatch;

#ifdef OF_AVAILABLE
	
	std::string builtInUiSettingsPath();
	void loadBuiltInUiSettings();
	void saveBuiltInUiSettings();
	float baseBuiltInUiScale = 1.f;
	float builtInUiScaleMultiplier = 1.f;

	void			_appExited(ofEventArgs &e);
	void			_draw(ofEventArgs &d);
	void			_update(ofEventArgs &d);
	bool			_keyPressed(ofKeyEventArgs &e);

	int														selectedItem;
	ofxRemoteUIBuiltInClient builtInClient;
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	void drawBuiltInImGui();
	void drawBuiltInImGuiWindow();
	void detachBuiltInImGui();
	void finishBuiltInImGui();
	ofxDearImGui builtInImGui;
	ImGuiContext *builtInImGuiContext = nullptr;
	ImGuiContext *hostImGuiContext = nullptr;
	unsigned int hostImGuiFrameHook = 0;
	unsigned int hostImGuiShutdownHook = 0;
	bool showBuiltInImGui = false;
	ImFont *builtInImGuiGroupFont = nullptr;
	char builtInImGuiFilter[256] = {};
	bool builtInImGuiSearchDescriptions = true;
	ofxRemoteUIImGuiSearch builtInImGuiSearch;
	char builtInImGuiPresetName[256] = {};
	std::unordered_map<std::string, std::string> builtInImGuiSelectedPresets;
	std::unordered_set<std::string> builtInImGuiCollapsedGroups;
	using BuiltInImGuiValues = std::unordered_map<std::string, RemoteUIParam>;
	std::array<BuiltInImGuiValues, 7> builtInImGuiSlots;
	BuiltInImGuiValues builtInImGuiLaunchValues;
	BuiltInImGuiValues builtInImGuiUndoValues;
	std::string builtInImGuiUndoGesture;
	#endif
	ofxRemoteUISimpleNotifications							onScreenNotifications;

	std::vector<std::string>										presetsCached; //for the built in client
	std::unordered_map<std::string, vector<std::string> > 		groupPresetsCached;
	int 													selectedGroupPreset;
	int 													selectedPreset;
	std::string												lastChosenPreset;
	int														selectedColorComp; // [0..3]

	bool													headlessMode;
	std::string												dataPath;

	void			refreshPresetsCache();
	bool deleteBuiltInPreset(const std::string &name, const std::string &group);

	std::string 			cleanCharsForFileSystem(const std::string & s);

	#ifdef TARGET_OSX
	#ifdef RUI_ENABLE_QUERYSERVER
	//this is OSX only as it relies on Bonjour advertizing for it to work with Vezér
	//windows possible but will require additional installs/libs so on hold for now
	OscQueryServerMgr *	oscQueryServer = nullptr;
										//this allows any other app getting a proper list of all the parameters available
										//https://imimot.com/help/vezer/osc-track-extras/#osc-query-server-support
										//follows https://github.com/mrRay/OSCQueryProposal
	#endif
	#endif
#endif

	//keep track of params we added and then removed
	std::unordered_map<std::string, RemoteUIParam>			params_removed;		// params to not show in the GUI, but to keep around to make sure they stay saved in the XML
	std::unordered_map<int, std::string>						orderedKeys_removed; // used to keep the order in which the params were added
	bool														sentParamsToClient = false; //keep track of a client having been connected far enough for us to send them param list
	std::map<std::string, RemoteUIServerValueWatch> 			varWatches;
	std::vector<std::string> pendingParamsToSend; // registration order; protected by dataMutex
	std::vector<std::string> syncParams;
	std::set<std::string> syncUnacknowledged;
	std::size_t syncCursor = 0;
	int syncToken = 0;
	float syncSendDelayRemaining = 0.f;
	bool syncAwaitingAck = false;
	bool syncRetryPending = false;
	int syncRetryCount = 0;
	std::string syncClientIP;
	static ofxRemoteUIServer* 								singleton;

	//handle params that are to be ignored when loading presets
	std::vector<std::string>									paramsToIgnoreWhenLoadingPresets;


	#ifndef NO_RUI_WEB_INTERFACE
	// WebSockets (OSC Port + 1)
	void    					setupWebSocket(int port);
	//ofxOscMessage			jsonToOsc(ofJson & json);
	std::string				oscToJson(const ofxOscMessage & m);
	Poco::Net::HTTPServer * 	wsHttpServer = nullptr;
	WebSocketState			wsState;

	// HttpServer to host GUI (OSC Port + 2)
	ofxRemoteUIWebServer webServer;
	int  webPort;
	void startWebServer(int port);
	#endif

};

#endif

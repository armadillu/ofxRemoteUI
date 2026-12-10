//
//  ofxRemoteUI.h
//  emptyExample
//
//  Created by Oriol Ferrer Mesià on 09/01/13.
//
//

#ifndef _ofxRemoteUIClient__
#define _ofxRemoteUIClient__

// you will need to add this to your "Header Search Path" for ofxOsc to compile
// ../../../addons/ofxOsc/libs ../../../addons/ofxOsc/libs/oscpack ../../../addons/ofxOsc/libs/oscpack/src ../../../addons/ofxOsc/libs/oscpack/src/ip ../../../addons/ofxOsc/libs/oscpack/src/ip/posix ../../../addons/ofxOsc/libs/oscpack/src/ip/win32 ../../../addons/ofxOsc/libs/oscpack/src/osc ../../../addons/ofxOsc/src
#include "ofxRemoteUI.h"
#include "ofxOsc.h"
#include <map>
#include <set>
#include <vector>
#include "ofxRemoteUINeigbors.h"

#define OSC_CHECK	if(!OSCsetup) { printf("OSC NOT SETUP!\n");return; }

class ofxRemoteUIClient: public ofxRemoteUI{

public:

	ofxRemoteUIClient();
	bool setup(std::string address, int port = OFXREMOTEUI_PORT);
	void update(float dt);
	void updateAutoDiscovery(float dt);

	void connect();
	void disconnect();

	// Watch state is authoritative on the server and refreshed on sync.
	void setParamWatched(const std::string &name, bool watched);
	void removeAllParamWatches();
	bool isParamWatched(const std::string &name) const;
	void requestCompleteUpdate(); //ask the server to send us all params and presets
	void requestUnacknowledgedUpdate(); //legacy full update without acknowledgements
	bool isSyncingParameters() const { return syncRequestPending || legacySyncPending || (syncInProgress && !syncCompleted); }
	std::size_t getSyncReceivedCount() const { return syncOrder.size(); }
	int getSyncTotalCount() const { return syncTotalCount; } // unknownParameterCount until the server provides a total

	void restoreAllParamsToInitialXML();
	void restoreAllParamsToDefaultValues();
	void saveCurrentStateToDefaultXML();

	//work with presets
	void setPreset(const std::string &preset); //tell server to choose a preset
	void savePresetWithName(const std::string &presetName); //take current params and make a preset with them
	void deletePreset(const std::string &presetName); //delete preset with this name

	//work with group presets
	void setGroupPreset(const std::string &preset, const std::string &group); //tell server to choose a preset
	void saveGroupPresetWithName(const std::string &presetName, const std::string &group); //take current params and make a preset with them
	void deleteGroupPreset(const std::string &presetName, const std::string &group); //delete preset with this name


	//by doing this you allow ofxRemoteUIClient to modify your params
	//you can find out which params got changed by calling getChangedParamsList()
	void trackParam(const std::string &paramName, float* param);
	void trackParam(const std::string &paramName, bool* param);
	void trackParam(const std::string &paramName, int* param);
	void trackParam(const std::string &paramName, std::string* param);
	void trackParam(const std::string &paramName, unsigned char* param); //color! 4 components!
	void trackParam(const std::string &paramName, int* param, const std::vector<std::string> &list);

	//this makes the ofxRemoteUIClient fetch the current values of your param
	//and send it to the server (will take actual value from the supplied pointer in trackParam())
	void sendTrackedParamUpdate(const std::string &paramName);

	// Notify a supporting server that a numeric slider drag ended.
	void sendSliderReleased(const std::string &paramName);

	//send an "untracked" param, manually
	void sendUntrackedParamUpdate(const RemoteUIParam &p, const std::string &paramName) override;
	void markParamModifiedNow(const std::string &paramName);
    
    // Send message via OSC
    void sendMessage(const ofxOscMessage & m);

	//get notified when server gets back to us
	void setCallback( void (*callb)(RemoteUIClientCallBackArg) );
	//if you want to get notified when stuff happens, implement a callback method like this:
	//
	//	void clientCallback(RemoteUIClientCallBackArg arg){
	//		switch (arg.action) {
	//			case SERVER_SENT_FULL_PARAMS_UPDATE:break;
	//			case SERVER_PRESETS_LIST_UPDATED:break;
	//			case SERVER_DISCONNECTED:break;
	//			default:break;
	//		}
	//	}

	std::vector<Neighbor> getNeighbors();
	bool isReadyToSend();
	bool isSetup();

private:
	bool serverSupportsSliderRelease = false;
	void acknowledgeSyncParam(int token, const std::string &name);
	bool helloPending = false;
	float helloWarningTimer = 0.f;
	int helloRetries = 0;
	int syncToken = 0;
	bool syncInProgress = false;
	bool syncCompleted = false;
	bool syncRequestPending = false;
	bool legacySyncPending = false;
	float syncRequestTimer = 0.f;
	float syncNoProgressTimer = 0.f;
	std::map<int, std::string> syncOrder;
	int syncTotalCount = ofxRemoteUISyncSettings::unknownParameterCount;
	int syncRetryCount = 0;

	void 				removeParamFromDB(const std::string & paramName);

	void					fillPresetListFromMessage(const ofxOscMessage &m);

	std::set<std::string> watchedParams;
	bool					OSCsetup;
	std::string				host;
	int						pendingOperations;
	ofxOscReceiver			broadcastReceiver;
	ofxRemoteUINeigbors		closebyServers;

	void (*callBack)(RemoteUIClientCallBackArg);

};

#endif

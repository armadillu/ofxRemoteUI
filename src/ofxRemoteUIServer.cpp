//
//  ofxRemoteUI.cpp
//  emptyExample
//
//  Created by Oriol Ferrer Mesià on 09/01/13.
//
//


#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <WinBase.h>
#endif

#include <iostream>
#include <algorithm>
#include <string>
#include <string.h>
#ifdef __APPLE__
	#include "dirent.h"
	#include <mach-o/dyld.h>	/* _NSGetExecutablePath */
	#include <netinet/in.h>
	#include <arpa/inet.h>
#endif

#include <sys/stat.h>
#include <time.h>
#include <cstdarg>

#include "ofxRemoteUIServer.h"

#ifdef TARGET_IOS
#include "ofxiOS.h"
#endif

#ifdef OF_AVAILABLE
#include "ofJson.h"
#include <cmath>
#ifndef TARGET_OF_IOS
	#include "ofAppNoWindow.h"
#endif

#endif

#ifndef NO_RUI_WEB_INTERFACE
	#include "Poco/Net/WebSocket.h"
	#include "Poco/Net/ServerSocket.h"

	using Poco::Net::ServerSocket;
	using Poco::Net::WebSocket;
	using Poco::Net::WebSocketImpl;
#endif


#ifdef OF_AVAILABLE
#include "ofxRemoteUIBuiltInClient.inl"
#ifdef RUI_HAS_BUILT_IN_IMGUI
#include "ofxRemoteUIBuiltInImGui.inl"
#endif
#endif

using namespace std;

ofxRemoteUIServer* ofxRemoteUIServer::singleton = NULL;

ofxRemoteUIServer* ofxRemoteUIServer::instance(){
	if (!singleton){   // Only allow one instance of class to be generated.
		singleton = new ofxRemoteUIServer();
	}
	return singleton;
}


ofxRemoteUIServer::ofxRemoteUIServer(){

	enabled = true;
	showUIduringEdits = false;
	autoDraw = true;
	readyToSend = false;
	saveToXmlOnExit = true;
	autoBackups = false; //off by default
	broadcastTime = OFXREMOTEUI_BORADCAST_INTERVAL + 0.05;
	timeSinceLastReply = avgTimeSinceLastReply = 0;
	waitingForReply = false;
	colorSet = false;
	computerName = binaryName = "";
	directoryPrefix = "";
	#ifdef TARGET_IOS
	directoryPrefix = ofxiOSGetDocumentsDirectory();
	#endif
	callBack = NULL;
	upcomingGroup = OFXREMOTEUI_DEFAULT_PARAM_GROUP;
	verbose_ = false;
	threadedUpdate = false;
	drawNotifications = true;
	showUI = false;
	loadedFromXML = false;
	clearXmlOnSaving = false;
	// Initialize the group-color table.
	colorTableIndex = 0;
	broadcastCount = 0;
	newColorInGroupCounter = 1;
	showInterfaceKey = '\t';
#ifdef OF_AVAILABLE

	selectedColorComp = 0;
	selectedPreset = selectedGroupPreset = 0;
	selectedItem = -1;	
	//ofSeedRandom(1979);
	headlessMode = false;

	const int numHues = 9;
	for (int i = 0; i < numHues; ++i) {
		const float hue = fmod(i * (255.0f / numHues), 255.0f);
		colorTables.emplace_back(ofColor::fromHsb(hue, 255.0f, 255.0f, BG_COLOR_ALPHA));
	}

	ofAddListener(eventShowParamUpdateNotification, this, &ofxRemoteUIServer::onShowParamUpdateNotification);
#else
	const int a = 44;

	colorTables.emplace_back(ofColor(255, 102, 102, a));
	colorTables.emplace_back(ofColor(255, 204, 102, a));
	colorTables.emplace_back(ofColor(255, 255, 102, a));
	colorTables.emplace_back(ofColor(204, 255, 102, a));
	colorTables.emplace_back(ofColor(102, 255, 102, a));
	colorTables.emplace_back(ofColor(102, 255, 204, a));
	colorTables.emplace_back(ofColor(102, 255, 255, a));
	colorTables.emplace_back(ofColor(102, 204, 255, a));
	colorTables.emplace_back(ofColor(102, 102, 255, a));
	colorTables.emplace_back(ofColor(204, 102, 255, a));
	colorTables.emplace_back(ofColor(255, 102, 255, a));
	colorTables.emplace_back(ofColor(255, 111, 207, a));
#endif

}

ofxRemoteUIServer::~ofxRemoteUIServer(){
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	finishBuiltInImGui();
	#endif
	RLOG_NOTICE << "~ofxRemoteUIServer()" ;
	#ifdef OF_AVAILABLE
	ofRemoveListener(eventShowParamUpdateNotification, this, &ofxRemoteUIServer::onShowParamUpdateNotification);
	ofAddListener(ofEvents().exit, this, &ofxRemoteUIServer::_appExited, OF_EVENT_ORDER_BEFORE_APP); //to save to xml, disconnect, etc
	ofAddListener(ofEvents().keyPressed, this, &ofxRemoteUIServer::_keyPressed, OF_EVENT_ORDER_BEFORE_APP);
	ofAddListener(ofEvents().update, this, &ofxRemoteUIServer::_update, OF_EVENT_ORDER_BEFORE_APP);
	ofAddListener(ofEvents().draw, this, &ofxRemoteUIServer::_draw, OF_EVENT_ORDER_AFTER_APP + 110); //last thing to draw
	#endif
}


void ofxRemoteUIServer::setCallback( void (*callb)(RemoteUIServerCallBackArg) ){
	callBack = callb;
}


void ofxRemoteUIServer::close(){
	if(readyToSend){
		sendCIAO();
	}
	if(threadedUpdate){
		#ifdef OF_AVAILABLE
		stopThread();
		RLOG_NOTICE << "Closing; waiting for update thread to end..." ;
		waitForThread();
		#endif
	}
}


void ofxRemoteUIServer::setParamGroup(string g){
	g = cleanCharsForFileSystem(g);
	upcomingGroup = g;
	newColorInGroupCounter = 1;
	setNewParamColor(1);
	setNewParamColorVariation(true);
	addSpacer(g);
}


void ofxRemoteUIServer::unsetParamColor(){
	colorSet = false;
}


void ofxRemoteUIServer::setNewParamColorVariation(bool dontChangeVariation){
	paramColorCurrentVariation = paramColor;
	if(!dontChangeVariation){
		newColorInGroupCounter++;
	}
	int offset = newColorInGroupCounter%2;
	paramColorCurrentVariation.a = BG_COLOR_ALPHA + offset * BG_COLOR_ALPHA * 0.75;
}


void ofxRemoteUIServer::setNewParamColor(int num){
	for(int i = 0; i < num; i++){
		colorSet = true;
		paramColor = colorTables[colorTableIndex];
		paramColorCurrentVariation = paramColor;
		int offset = newColorInGroupCounter%2;
		paramColorCurrentVariation.a = BG_COLOR_ALPHA + offset * BG_COLOR_ALPHA * 0.75;
		colorTableIndex++;
		if(colorTableIndex>= colorTables.size()){
			colorTableIndex = 0;
		}
	}
}


void ofxRemoteUIServer::removeParamFromDB(const string & paramName, bool permanently){

	dataMutex.lock();
	auto it = params.find(paramName);

	if (it != params.end()){

		RLOG_NOTICE << "Removing Param '" << paramName << "' from DB! (permanentlty:" << permanently << ")" ;

		//remove the param trace as being sent over OSC , in case they want to add it again 
		auto it2 = paramsSentOverOsc.find(paramName);
		if(it2 != paramsSentOverOsc.end()){
			paramsSentOverOsc.erase(it2);
		}
		syncUnacknowledged.erase(paramName);
		pendingParamsToSend.erase(std::remove(pendingParamsToSend.begin(), pendingParamsToSend.end(), paramName), pendingParamsToSend.end());

        if(!permanently){
            //keep it in the removed struct
            RemoteUIParam saved = it->second;
            if(saved.readValueBinding) saved.readValueBinding(saved);
            saved.readValueBinding = nullptr;
            saved.writeValueBinding = nullptr;
            params_removed[paramName] = saved;
            orderedKeys_removed[orderedKeys_removed.size()] = paramName;
        }

		removeParamWatch(paramName);
		#ifdef RUI_HAS_BUILT_IN_IMGUI
		builtInImGuiLaunchValues.erase(paramName);
		builtInImGuiUndoValues.erase(paramName);
		if (builtInImGuiUndoGesture == paramName) builtInImGuiUndoGesture.clear();
		#endif
		params.erase(it);

		it = paramsFromCode.find(paramName);
		if (it != paramsFromCode.end()) paramsFromCode.erase(paramsFromCode.find(paramName));

		it = paramsFromXML.find(paramName);
		if (it != paramsFromXML.end()) paramsFromXML.erase(it);

		auto it3 = paramsWereLoadedFromXML.find(paramName);
		if(it3 != paramsWereLoadedFromXML.end()) paramsWereLoadedFromXML.erase(it3);

		//re-create orderedKeys ignoring the param we are about to remove
		recreateOrderedKeysWithoutParam(paramName);

		sendREMp(paramName);

	}else{
		RLOG_ERROR << "removeParamFromDB() >> trying to delete an nonexistent param (" << paramName << ")" ;
	}
	dataMutex.unlock();
}

void ofxRemoteUIServer::removeAllParams(){
	dataMutex.lock();

	removeAllParamWatches();
	params.clear();
	orderedKeys.clear();
	presetNames.clear();
	paramsChangedSinceLastCheck.clear();
	paramsFromCode.clear();
	paramsFromXML.clear();
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	builtInImGuiLaunchValues.clear();
	builtInImGuiUndoValues.clear();
	builtInImGuiUndoGesture.clear();
	#endif
	paramsWereLoadedFromXML.clear();
	paramsSentOverOsc.clear();
	syncUnacknowledged.clear();
	pendingParamsToSend.clear();

	dataMutex.unlock();

}

void ofxRemoteUIServer::recreateOrderedKeysWithoutParam(const string & removedParam){

	vector<string> myOrderedKeys;
	for(auto iterator = orderedKeys.begin(); iterator != orderedKeys.end(); iterator++) {
		if (iterator->second != removedParam){
			myOrderedKeys.emplace_back(iterator->second);
		}
	}
	orderedKeys.clear();
	for(int i = 0; i < myOrderedKeys.size(); i++){
		orderedKeys[i] = myOrderedKeys[i];
	}
}


void ofxRemoteUIServer::setDirectoryPrefix(const string & _directoryPrefix){
	directoryPrefix = _directoryPrefix;
	RLOG_NOTICE << "Directory Prefix set to '" << directoryPrefix << "'";
	#ifdef OF_AVAILABLE
	ofDirectory d;
	d.open(getFinalPath(OFXREMOTEUI_PRESET_DIR));
	if(!d.exists()){
		d.create(true);
	}
	#endif
}


void ofxRemoteUIServer::saveParamToXmlSettings(const RemoteUIParam& param, const string &key, ofxXmlSettings & s, XmlCounter & c){

	RemoteUIParam t = param;
	if(t.readValueBinding) t.readValueBinding(t);

	switch (t.type) {

		case REMOTEUI_PARAM_FLOAT:{
			float v = t.floatValAddr ? *t.floatValAddr : t.floatVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.setValue(OFXREMOTEUI_FLOAT_PARAM_XML_TAG, (double)v, c.numFloats);
			s.setAttribute(OFXREMOTEUI_FLOAT_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, key, c.numFloats);
			c.numFloats++;
			}break;
		case REMOTEUI_PARAM_INT:{
			int v = t.intValAddr ? *t.intValAddr : t.intVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.setValue(OFXREMOTEUI_INT_PARAM_XML_TAG, (int)v, c.numInts);
			s.setAttribute(OFXREMOTEUI_INT_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, key, c.numInts);
			c.numInts++;
			}break;
		case REMOTEUI_PARAM_COLOR:{
			unsigned char r, g, b, a;
			if (t.redValAddr){
				r = *t.redValAddr;
				g = *(t.redValAddr+1);
				b = *(t.redValAddr+2);
				a = *(t.redValAddr+3);
			}else{
				r = t.redVal; g = t.greenVal; b = t.blueVal; a = t.alphaVal;
			}
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << r << " " << g << " " << b << " " << a << ") to XML" ;
			s.setValue(string(OFXREMOTEUI_COLOR_PARAM_XML_TAG) + ":R", (int)r, c.numColors);
			s.setValue(string(OFXREMOTEUI_COLOR_PARAM_XML_TAG) + ":G", (int)g, c.numColors);
			s.setValue(string(OFXREMOTEUI_COLOR_PARAM_XML_TAG) + ":B", (int)b, c.numColors);
			s.setValue(string(OFXREMOTEUI_COLOR_PARAM_XML_TAG) + ":A", (int)a, c.numColors);
			s.setAttribute(OFXREMOTEUI_COLOR_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, key, c.numColors);
			c.numColors++;
			}break;
		case REMOTEUI_PARAM_ENUM:{
			int v = t.intValAddr ? *t.intValAddr : t.intVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.setValue(OFXREMOTEUI_ENUM_PARAM_XML_TAG, v, c.numEnums);
			s.setAttribute(OFXREMOTEUI_ENUM_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, key, c.numEnums);
			c.numEnums++;
			}break;
		case REMOTEUI_PARAM_BOOL:{
			bool v = t.boolValAddr ? *t.boolValAddr : t.boolVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.setValue(OFXREMOTEUI_BOOL_PARAM_XML_TAG, (bool)v, c.numBools);
			s.setAttribute(OFXREMOTEUI_BOOL_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, key, c.numBools);
			c.numBools++;
			}break;
		case REMOTEUI_PARAM_STRING:{
			string v = t.stringValAddr ? *t.stringValAddr : t.stringVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.setValue(OFXREMOTEUI_STRING_PARAM_XML_TAG, (string)v, c.numStrings);
			s.setAttribute(OFXREMOTEUI_STRING_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, key, c.numStrings);
			c.numStrings++;
			}break;

		case REMOTEUI_PARAM_SPACER:
			if(verbose_) RLOG_NOTICE << "Skipping save of spacer '" << key << "' to XML" ;
			break;

		default:
			break;
	}
}

#ifdef OF_AVAILABLE
void ofxRemoteUIServer::saveParamToXmlSettings(const RemoteUIParam& param, const string & key, pugi::xml_node & s, int index, bool active){

	//1st att is name
	s.append_attribute("name").set_value(key.c_str());

	RemoteUIParam t = param;
	if(t.readValueBinding) t.readValueBinding(t);

	switch (t.type) {

		case REMOTEUI_PARAM_FLOAT:{
			float v = t.floatValAddr ? *t.floatValAddr : t.floatVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.append_child(pugi::node_pcdata).set_value(ofToString(v).c_str());
			s.append_attribute("type").set_value("float");
			}break;

		case REMOTEUI_PARAM_INT:{
			int v = t.intValAddr ? *t.intValAddr : t.intVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.append_attribute("type").set_value("int");
			s.append_child(pugi::node_pcdata).set_value(ofToString(v).c_str());
			}break;

		case REMOTEUI_PARAM_COLOR:{
			unsigned char r, g, b, a;
			if (t.redValAddr){
				r = *t.redValAddr;
				g = *(t.redValAddr+1);
				b = *(t.redValAddr+2);
				a = *(t.redValAddr+3);
			}else{
				r = t.redVal; g = t.greenVal; b = t.blueVal; a = t.alphaVal;
			}
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << r << " " << g << " " << b << " " << a << ") to XML";
			s.append_attribute("type").set_value("color");
			s.append_attribute("c0.red").set_value(ofToString((int)r).c_str());
			s.append_attribute("c1.green").set_value(ofToString((int)g).c_str());
			s.append_attribute("c2.blue").set_value(ofToString((int)b).c_str());
			s.append_attribute("c3.alpha").set_value(ofToString((int)a).c_str());
			}break;

		case REMOTEUI_PARAM_ENUM:{
			int v = t.intValAddr ? *t.intValAddr : t.intVal;
			if(verbose_) RLOG_NOTICE << "saving '" << key << "' (" << v <<") to XML" ;
			s.append_attribute("type").set_value("enum");
			s.append_child(pugi::node_pcdata).set_value(ofToString(v).c_str());
			}break;

		case REMOTEUI_PARAM_BOOL:{
			bool v = t.boolValAddr ? *t.boolValAddr : t.boolVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.append_attribute("type").set_value("bool");
			s.append_child(pugi::node_pcdata).set_value(ofToString(v).c_str());
			}break;

		case REMOTEUI_PARAM_STRING:{
			string v = t.stringValAddr ? *t.stringValAddr : t.stringVal;
			if(verbose_) RLOG_NOTICE << "Saving '" << key << "' (" << v <<") to XML" ;
			s.append_attribute("type").set_value("string");
			s.append_child(pugi::node_pcdata).set_value(v.c_str());
			}break;

		case REMOTEUI_PARAM_SPACER:{
			if(verbose_) RLOG_NOTICE << "Save spacer '" << key << "' to XML" ;
			s.append_attribute("type").set_value("group");
			string comment = " # " + ofToString(key) + " ################################################################################# ";
			s.parent().insert_child_before(pugi::node_comment, s).set_value(comment.c_str());
			
			}break;

		case REMOTEUI_PARAM_UNKNOWN:
			RLOG_ERROR << "Unknown param type at saveParamToXmlSettings()";
			break;
	}

	if(!active){
		s.append_attribute("disabled").set_value("1");
	}
}

#endif

void ofxRemoteUIServer::saveGroupToXML(string fileName, const string &groupName, bool oldFormat){
	#ifdef OF_AVAILABLE
	fileName = getFinalPath(fileName);
	ofDirectory d;
	string path = getFinalPath(string(OFXREMOTEUI_PRESET_DIR) + "/" + groupName);
	d.open(path);
	if(!d.exists()){
		d.create(true);
	}
	#else
	#if defined(_WIN32)
	_mkdir(path.c_str());
	#else
	mkdir(fileName.c_str(), 0777);
	#endif
	#endif

	#ifdef OF_AVAILABLE
	if(oldFormat){
		saveGroupToXMLv1(fileName, groupName);
	}else{
		saveToXMLv2(fileName, groupName); //save to v2 no matter what
	}
	#else
	saveGroupToXMLv1(fileName, groupName);
	#endif
}


void ofxRemoteUIServer::saveToXML(const string &fileName, bool oldFormat){

	#ifdef OF_AVAILABLE
	if(oldFormat){
		saveToXMLv1(fileName);
	}else{
		saveToXMLv2(fileName, ""); //upgrade xml files to the new format, never save with v1
	}
	#else
	saveToXMLv1(fileName);
	#endif
}


#ifdef OF_AVAILABLE
void ofxRemoteUIServer::saveToXMLv2(string fileName, const string &groupName){

	bool savingGroupOnly = groupName.size() != 0;
	if(!savingGroupOnly){
		saveSettingsBackup(); //every time , before we save
	}

	if(!savingGroupOnly){
		fileName = getFinalPath(fileName);
	}

	RLOG_NOTICE << "Saving to XML (using the V2 format) '" << fileName << "'" ;
	pugi::xml_document s;

	pugi::xml_node root = s.append_child(OFXREMOTEUI_XML_ROOT_TAG);
	root.append_child(OFXREMOTEUI_XML_V_TAG).append_child(pugi::node_pcdata).set_value(OFXREMOTEUI_XML_FORMAT_VER);
	pugi::xml_node paramsList = root.append_child(OFXREMOTEUI_XML_TAG);

	//save all params
	int numSaved = 0;

	dataMutex.lock();

	vector<string> savedParams;
	for(int i = 0; i < orderedKeys.size(); i++){
		string key = orderedKeys[i];
		RemoteUIParam &t = params[key];
		if(t.type != REMOTEUI_PARAM_UNKNOWN){
			bool save = false;
			if(savingGroupOnly){
				if( t.group != OFXREMOTEUI_DEFAULT_PARAM_GROUP && t.group == groupName ){
					save = true;
				}
			}else{
				save = true;
			}
			if(save){
				auto thisParamXml = paramsList.append_child("P");
				saveParamToXmlSettings(t, key, thisParamXml, numSaved, true);
				numSaved++;
				savedParams.emplace_back(key);
			}
		}else{
			RLOG_WARNING << "param '" << key << "' not found in DB!";
		}
	}

	if(!savingGroupOnly){ //group presets dont save disabled stuff
		//add comment separating enabled params from disabled params
		if(orderedKeys_removed.size()){
			paramsList.append_child(pugi::node_comment).set_value("                                                                                                  ");
			paramsList.append_child(pugi::node_comment).set_value(" ###################################### DISABLED PARAMS ######################################### ");
			paramsList.append_child(pugi::node_comment).set_value("                                                                                                  ");
		}
		//save removed params
		int c = 0;
		for(int i = 0; i < orderedKeys_removed.size(); i++){
			string key = orderedKeys_removed[i];
			if (find(savedParams.begin(), savedParams.end(), key) == savedParams.end()){
				RemoteUIParam &t = params_removed[key];
				auto thisParamXml = paramsList.append_child("P");
				saveParamToXmlSettings(t, key, thisParamXml, numSaved + c, false);
				savedParams.emplace_back(key);
				c++;
			}else{
				//param is defined as both params_removed[] and params[], most likely we loaded XML b4 we finished defining all code params...
				//we just make sure we dont save it twice in the XML, and we save the params[] version
			}
		}
	}
	if (!savingGroupOnly) {
		auto watches = root.append_child("WATCHES");
		for (const auto &name : paramsToWatch)
			watches.append_child("P").append_attribute("name").set_value(name.c_str());
	}
	dataMutex.unlock();

	if(!savingGroupOnly){ //group presets dont embed port
		root.append_child(OFXREMOTEUI_XML_PORT_TAG).append_child(pugi::node_pcdata).set_value(ofToString(port).c_str());
	}

	root.append_child(OFXREMOTEUI_XML_ENABLED_TAG).append_child(pugi::node_pcdata).set_value(ofToString(enabled).c_str());

	//s.save(fileName); //this is replaced by the code below to avoid this crash on exit https://github.com/openframeworks/openFrameworks/issues/5298
	struct xml_string_writer: pugi::xml_writer{
		std::string result;
		virtual void write(const void* data, size_t size){
			result.append(static_cast<const char*>(data), size);
		}
	};

	xml_string_writer writer;
	s.print(writer);

	ofstream myfile;
	string fullPath = dataPath + "/" + fileName;
	myfile.open(fullPath.c_str());
	myfile << writer.result;
	myfile.close();
	RLOG_NOTICE << "Done saving! (using the V2 format) '" << fileName << "'" ;

}
#endif

void ofxRemoteUIServer::loadPresetNamed(const std::string &presetName){
	bool ok = false;
	string path = getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + presetName;
	string ext = ofFilePath::getFileExt(path);
	if (ext != OFXREMOTEUI_PRESET_FILE_EXTENSION){
		path += "." + string(OFXREMOTEUI_PRESET_FILE_EXTENSION);
	}
	loadFromXMLv2(path);
	RemoteUIServerCallBackArg cbArg;
	cbArg.action = SERVER_DID_PROGRAMATICALLY_LOAD_PRESET;
	cbArg.msg = presetName;
	if(callBack) callBack(cbArg);
	#ifdef OF_AVAILABLE
	ofNotifyEvent(clientAction, cbArg, this);
	#endif
}

vector<string> ofxRemoteUIServer::loadFromXML(string fileName){

	vector<string> empty;
	#ifdef OF_AVAILABLE
	fileName = getFinalPath(fileName);
	#endif

	ofxXmlSettings s;
	bool exists = s.loadFile(fileName);
	RLOG_NOTICE << "Loading from XML! \"" << fileName << "\"";

	#ifdef OF_AVAILABLE
	if(!exists){
		string extension = ofFilePath::getFileExt(fileName);
		if(extension == OFXREMOTEUI_PRESET_FILE_EXTENSION){ //loading "rui" file not found
			string ruiFileName = fileName;
			fileName = fileName.substr(0, fileName.size() - extension.size());
			fileName += "xml"; //legacy file extension
			exists = s.loadFile(fileName);
			RLOG_WARNING << "Can't find file! Trying out legacy file extension at! \"" << fileName << "\"";
			if(exists){ //same file as .xml exists?
				ofFile::moveFromTo(fileName, ruiFileName); //then rename it to .rui
				fileName = ruiFileName;
			}
		}
	}
	#endif

	if (exists){
		bool newVersion = s.getNumTags(string(OFXREMOTEUI_XML_ROOT_TAG) + ":" + string(OFXREMOTEUI_XML_V_TAG)) > 0;
		#ifdef OF_AVAILABLE
		if( newVersion ){ //if we have a version tag, it must be v2
			return loadFromXMLv2(fileName);
		}else{ //no version tag, so this is v1
			return loadFromXMLv1(fileName);
		}
		#else
		loadFromXMLv1(fileName);
		newVersion = false;
		#endif
	}else{
		RLOG_ERROR << "Can't load XML from \"" << fileName << "\"";
	}
	return empty;
}

#ifdef OF_AVAILABLE
vector<string> ofxRemoteUIServer::loadFromXMLv2(const string &fileName){

	vector<string> loadedParams;
	unordered_map<string, bool> readKeys; //to keep track of duplicated keys;

	ofXml xml;
	bool loaded = xml.load(fileName);
	if(!loaded){
		RLOG_ERROR << "Can't load XML file at " << fileName;
		return loadedParams;
	}

	auto root = xml.findFirst("//" + string(OFXREMOTEUI_XML_ROOT_TAG));
	auto watchesXml = root.getChildren("WATCHES");
	auto paramsXml = xml.findFirst("//" + string(OFXREMOTEUI_XML_ROOT_TAG) + "/" + string(OFXREMOTEUI_XML_TAG)).getChildren("P");

	dataMutex.lock();

	for(auto & s : paramsXml){

		string paramName = s.getAttribute("name").getValue();
		string type = s.getAttribute("type").getValue();
		bool inactive = s.getAttribute("disabled").getValue() == "1";

		if (std::find(paramsToIgnoreWhenLoadingPresets.begin(), paramsToIgnoreWhenLoadingPresets.end(), paramName) !=
			paramsToIgnoreWhenLoadingPresets.end()){
			RLOG_NOTICE << "Ignoring the param \"" << paramName << "\" defined in preset because its in the ignore list.";
			continue;
		}

		auto it = params.find(paramName);
		bool isAParamWeKnowOf = it != params.end();

		if (readKeys.find(paramName) == readKeys.end()){ //lets not read keys twice, only read the first one we find in xml

			if(type.length() >	0){

				readKeys[paramName] = true;
				loadedParams.emplace_back(paramName);
				RemoteUIParam p;

				if(isAParamWeKnowOf){
					p = params[paramName];
				}

				switch (type[0]){

					case 'f':{ //float
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_FLOAT;
							p.floatVal = s.getFloatValue();
						}else{
							if(p.type != REMOTEUI_PARAM_FLOAT){ RLOG_ERROR << "type mismatch parsing '" << paramName << "'. Ignoring it!"; break;}
							float val;
							if(loadFromXmlClampsToValidRange){
								val = ofClamp(s.getFloatValue(), p.minFloat, p.maxFloat);
							}else{
								val = s.getFloatValue();
							}
							p.floatVal = val;
							if(p.floatValAddr) *p.floatValAddr = val;
							p.applyValueBinding();
							if(verbose_) RLOG_NOTICE << "loading a FLOAT '" << paramName <<"' (" << ofToString(p.floatVal, 3) << ") from XML" ;
						}
					}break;

					case 'i':{ //int
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_INT;
							p.intVal = s.getIntValue();
						}else{
							if(p.type != REMOTEUI_PARAM_INT){ RLOG_ERROR << "type mismatch parsing '" << paramName << "'. Ignoring it!"; break;}
							int val;
							if(loadFromXmlClampsToValidRange){
								val = ofClamp(s.getIntValue(), p.minInt, p.maxInt);
							}else{
								val = s.getIntValue();
							}
							p.intVal = val;
							if(p.intValAddr) *p.intValAddr = val;
							p.applyValueBinding();
							if(verbose_) RLOG_NOTICE << "loading an INT '" << paramName <<"' (" << p.intVal << ") from XML" ;
						}
					}break;

					case 's':{ //string
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_STRING;
							p.stringVal = s.getValue();
						}else{
							if(p.type != REMOTEUI_PARAM_STRING){ RLOG_ERROR << "type mismatch parsing '" << paramName << "'. Ignoring it!"; break;}
							string val = s.getValue();
							p.stringVal = *p.stringValAddr = val;
							if(verbose_) RLOG_NOTICE << "loading a STRING '" << paramName <<"' (" << (string) *p.stringValAddr << ") from XML" ;
						}
					}break;

					case 'e':{ //enum
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_ENUM;
							p.intVal = s.getIntValue();
						}else{
							if(p.type != REMOTEUI_PARAM_ENUM){ RLOG_ERROR << "type mismatch parsing '" << paramName << "'. Ignoring it!"; break;}
							int val = ofClamp(s.getIntValue(), p.minInt, p.maxInt);
							p.intVal = *p.intValAddr = val;
							if(verbose_) RLOG_NOTICE << "loading an ENUM '" << paramName <<"' (" << (int) *p.intValAddr << ") from XML" ;
						}
					}break;

					case 'b':{ //bool
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_BOOL;
							p.boolVal = s.getIntValue();
						}else{
							if(p.type != REMOTEUI_PARAM_BOOL){ RLOG_ERROR << "type mismatch parsing '" << paramName << "'. Ignoring it!"; break;}
							bool val = s.getIntValue();
							p.boolVal = val;
							if(p.boolValAddr) *p.boolValAddr = val;
							p.applyValueBinding();
							if(verbose_) RLOG_NOTICE << "loading a BOOL '" << paramName <<"' (" << p.boolVal << ") from XML" ;
						}
					}break;

					case 'g':{ //group
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_SPACER;
							p.group = p.stringVal = paramName;
						}else{
							if(verbose_) RLOG_NOTICE << "skipping GROUP '" << paramName << "' from XML" ;
						}
					}break;


					case 'c':{ //color
						if (!isAParamWeKnowOf){
							p.type = REMOTEUI_PARAM_COLOR;
							p.redVal = s.getAttribute("c0.red").getIntValue();
							p.greenVal = s.getAttribute("c1.green").getIntValue();
							p.blueVal = s.getAttribute("c2.blue").getIntValue();
							p.alphaVal = s.getAttribute("c3.alpha").getIntValue();
						}else{
							if(p.type != REMOTEUI_PARAM_COLOR){ RLOG_ERROR << "type mismatch parsing '" << paramName << "'. Ignoring it!"; break;}
							unsigned char r = s.getAttribute("c0.red").getIntValue();
							unsigned char g = s.getAttribute("c1.green").getIntValue();
							unsigned char b = s.getAttribute("c2.blue").getIntValue();
							unsigned char a = s.getAttribute("c3.alpha").getIntValue();
							if(p.redValAddr != NULL){
								*p.redValAddr = p.redVal = r;
								*(p.redValAddr + 1) = p.greenVal = g;
								*(p.redValAddr + 2) = p.blueVal = b;
								*(p.redValAddr + 3) = p.alphaVal = a;
								if(verbose_) RLOG_NOTICE << "loading a COLOR '" << paramName <<"' (" << (int)*p.redValAddr << " " << (int)*(p.redValAddr + 1) << " " << (int)*(p.redValAddr + 2) << " " << (int)*(p.redValAddr + 3)  << ") from XML" ;
							}else{
								RLOG_ERROR << "ERROR at loading COLOR (" << paramName << ")" ;
							}
						}
					}break;
				}

				if(isAParamWeKnowOf){
					params[paramName] = p;
				}else{
					RLOG_VERBOSE << "Param '" << paramName << "' found in XML but not defined in source code! Keeping it arround to save back to XML";
					if (params_removed.find(paramName) == params_removed.end()){ //not added yet
						orderedKeys_removed[orderedKeys_removed.size()] = paramName;
					}
					params_removed[paramName] = p;
				}

				if(paramsWereLoadedFromXML.find(paramName) == paramsWereLoadedFromXML.end()){
					//if(isAParamWeKnowOf){ //defined in src by calling rui_share_param()
					paramsWereLoadedFromXML[paramName] = true;
					//}
					paramsFromXML[paramName] = p;
				}
			}
		}
	}

	vector<string> paramsNotInXML;
	for( auto ii = params.begin(); ii != params.end(); ++ii ){
		string paramName = (*ii).first;
		//param name found in xml
		if( find(loadedParams.begin(), loadedParams.end(), paramName) != loadedParams.end() ){

		}else{ //param name not in xml
			if ((*ii).second.type != REMOTEUI_PARAM_SPACER){ //spacers dont count as params really
				paramsNotInXML.emplace_back(paramName);
			}
		}
	}
	loadedFromXML = true;
	bool hasWatches = false;
	for (auto &watchList : watchesXml) {
		hasWatches = true;
		paramsToWatch.clear();
		onScreenNotifications.removeAllParamWatches();
		for (auto &watch : watchList.getChildren("P")) {
			string name = watch.getAttribute("name").getValue();
			if (!name.empty() && std::find(paramsToWatch.begin(), paramsToWatch.end(), name) == paramsToWatch.end())
				paramsToWatch.emplace_back(name);
		}
		break;
	}
	dataMutex.unlock();
	if (hasWatches) sendWatchList();
	return paramsNotInXML;
}

#endif


void ofxRemoteUIServer::restoreAllParamsToInitialXML(){

	dataMutex.lock();

	for( auto ii = params.begin(); ii != params.end(); ++ii ){
		string key = (*ii).first;
		if (params[key].type != REMOTEUI_PARAM_SPACER){
			if (paramsFromXML.find(key) != paramsFromXML.end()){
				auto & xmlP = paramsFromXML[key];
				auto & p = params[key];
				//params[key] = paramsFromXML[key];
				switch (p.type) {
					case REMOTEUI_PARAM_FLOAT:
						p.floatVal = xmlP.floatVal;
						break;
					case REMOTEUI_PARAM_ENUM:
					case REMOTEUI_PARAM_INT:
						p.intVal = xmlP.intVal;
						break;

					case REMOTEUI_PARAM_COLOR:
						p.redVal = xmlP.redVal;
						p.greenVal = xmlP.greenVal;
						p.blueVal = xmlP.blueVal;
						p.alphaVal = xmlP.alphaVal;
						break;

					case REMOTEUI_PARAM_BOOL:
						p.boolVal = xmlP.boolVal;
						break;

					case REMOTEUI_PARAM_STRING:
					case REMOTEUI_PARAM_SPACER:
						p.stringVal = xmlP.stringVal;
						break;
					default: break;
				}
				syncPointerToParam(key);
			}
		}
	}
	dataMutex.unlock();
}

void ofxRemoteUIServer::restoreAllParamsToDefaultValues(){
	dataMutex.lock();
	for( auto ii = params.begin(); ii != params.end(); ++ii ){
		string key = (*ii).first;
		params[key] = paramsFromCode[key];
		syncPointerToParam(key);
	}
	dataMutex.unlock();
}

void ofxRemoteUIServer::pushParamsToClient(){

	vector<string>changedParams = scanForUpdatedParamsAndSync();
	#ifdef OF_AVAILABLE
	dataMutex.lock();
	for(int i = 0 ; i < changedParams.size(); i++){
		string pName = changedParams[i];
		RemoteUIParam &p = params[pName];
		onScreenNotifications.addParamUpdate(pName, p, ofColor(p.r, p.g, p.b, p.a),
			p.type == REMOTEUI_PARAM_COLOR ?
			ofColor(p.redVal, p.greenVal, p.blueVal, p.alphaVal) :
			ofColor(0,0,0,0)
			);

	}
	dataMutex.unlock();
	#endif
	
	if(readyToSend
		#ifndef NO_RUI_WEB_INTERFACE
	   || wsState.connected
		#endif
	   ){
		vector<string>paramsList = getAllParamNamesList();
		syncAllParamsToPointers();
		sendUpdateForParamsInList(paramsList);
		sendREQU(true); //once all send, confirm to close the REQU
		//also send the presets list
		presetNames = getAvailablePresets();
		if (presetNames.size() == 0){
			presetNames.emplace_back(OFXREMOTEUI_NO_PRESETS);
		}
		sendPREL(presetNames);
	}
}


string ofxRemoteUIServer::getFinalPath(const string & p){

	#ifdef OF_AVAILABLE
	if (ofFilePath::isAbsolute(p)) return p;
	#endif

	if(directoryPrefix.size()){
		stringstream ss;
		ss << directoryPrefix << "/" << p;
		return ss.str();
	}
	return p;
}

void ofxRemoteUIServer::saveSettingsBackup(){

	#ifdef OF_AVAILABLE
	if(autoBackups){
		ofDirectory d;
		d.open( getFinalPath(OFXREMOTEUI_SETTINGS_BACKUP_FOLDER) );
		if (!d.exists()){
			ofDirectory::createDirectory(getFinalPath(OFXREMOTEUI_SETTINGS_BACKUP_FOLDER));
		}d.close();
		string basePath = OFXREMOTEUI_SETTINGS_BACKUP_FOLDER + string("/") + ofFilePath::removeExt(OFXREMOTEUI_SETTINGS_FILENAME) + ".";
		basePath = getFinalPath(basePath);
		for (int i = OFXREMOTEUI_NUM_BACKUPS - 1; i >= 0; i--){
			string originalPath = basePath + ofToString(i) + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
			string destPath = basePath + ofToString(i+1) + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
			ofFile og;
			og.open(originalPath);
			if ( og.exists() ){
				try{
					ofFile::moveFromTo(originalPath, destPath, true, true); //FIXME: complains on windows!
				}catch(...){}
			}
			og.close();
		}
		ofFile f;
		f.open(getFinalPath(OFXREMOTEUI_SETTINGS_FILENAME));
		if(f.exists()){
			try{
				ofFile::copyFromTo(getFinalPath(OFXREMOTEUI_SETTINGS_FILENAME), basePath + "0." + OFXREMOTEUI_PRESET_FILE_EXTENSION);
			}catch(...){}
		}
		f.close();
		if(verbose_) RLOG_NOTICE << "saving a backup of the current " << getFinalPath(OFXREMOTEUI_SETTINGS_FILENAME) << " in " << getFinalPath(OFXREMOTEUI_SETTINGS_BACKUP_FOLDER) ;
	}
	#endif
}

void ofxRemoteUIServer::setShouldBroadcastServerAddress(bool shouldBroadcast){
	userBroadcastPreference = shouldBroadcast;
}

bool ofxRemoteUIServer::getShouldBroadcastServerAddress(){
	return userBroadcastPreference;
}


void ofxRemoteUIServer::setup(int port_, float updateInterval_){

	#ifdef OF_AVAILABLE
		ofDirectory d;
		d.open(getFinalPath(OFXREMOTEUI_PRESET_DIR));
		if(!d.exists()){
			d.create(true);
		}

		#ifndef TARGET_OF_IOS
		const ofAppNoWindow * win = dynamic_cast<const ofAppNoWindow*>(ofGetWindowPtr());
		if(win){
			RLOG_NOTICE << "Running Headless mode!";
			headlessMode = true;
		}
		#endif
	#else
	#if defined(_WIN32)
		_mkdir(getFinalPath(OFXREMOTEUI_PRESET_DIR));
	#else
		mkdir(getFinalPath(OFXREMOTEUI_PRESET_DIR).c_str(), (mode_t)0777);
	#endif
	#endif

	//check for enabled
	string configFile;
	bool exists = true;
	ofxXmlSettings s;
	#ifdef OF_AVAILABLE

	dataPath = ofToDataPath("", true);
	bool wasEnabledB4setup = enabled;
	configFile = ofToDataPath(getFinalPath(OFXREMOTEUI_SETTINGS_FILENAME));
	exists = s.loadFile(configFile);
	
	if(exists){
		bool pushed = false;
		if(s.getNumTags(OFXREMOTEUI_XML_ROOT_TAG)){ //v2
			s.pushTag(OFXREMOTEUI_XML_ROOT_TAG);
			pushed = true;
		}
		if( s.getNumTags(OFXREMOTEUI_XML_ENABLED_TAG) > 0 ){
			enabled = (1 == s.getValue(OFXREMOTEUI_XML_ENABLED_TAG, 0));
			if(!wasEnabledB4setup){
				enabled = false;
				RLOG_WARNING << "xml config set to enabled=true, but we were disabled b4 setup. Launching disabled!";
			}
			if (!enabled){
				RLOG_WARNING << "launching disabled! " << OFXREMOTEUI_XML_ENABLED_TAG << " set to 0 in settings file.";
			}
		}
		if(pushed) s.popTag();
	}
	#else
	configFile = getFinalPath(OFXREMOTEUI_SETTINGS_FILENAME);
	enabled = true;
	#endif

	if(enabled){

		//setup the broadcasting
		string subnetMask;
		computerIP = getMyIP(userSuppliedNetInterface, subnetMask);
		doBroadcast = true;
		string multicastIP;
		
		if (computerIP != RUI_LOCAL_IP_ADDRESS) { // if addr is not 127.0.0.1
			
			struct in_addr host, mask, broadcast;
			char broadcast_address[INET_ADDRSTRLEN];
			// get broadcast
			if (inet_pton(AF_INET, computerIP.c_str(), &host) == 1 && inet_pton(AF_INET, subnetMask.c_str(), &mask) == 1) {
				broadcast.s_addr = host.s_addr | ~mask.s_addr;
			} else {
				// Failed converting strings to ip
			}
			
			if (inet_ntop(AF_INET, &broadcast, broadcast_address, INET_ADDRSTRLEN) != NULL) {
				multicastIP = string(broadcast_address);
			} else {
				// Failed converting ip to string
			}
		} else {
			// Go with default guess
			multicastIP = "255.255.255.255";
		}

		#ifdef OF_AVAILABLE
		#ifdef _WIN32
		if (multicastIP == "255.255.255.255"){
			doBroadcast = false; //windows crashes on bradcast if no devices are up!
			RLOG_WARNING << "no network interface found, we will not broadcast ourselves";
		}
		#endif
		#endif

		//find out some info about the host
		if (computerName.size() == 0){
			#ifdef OF_AVAILABLE
				#ifdef _WIN32
					char buffer[MAX_COMPUTERNAME_LENGTH + 1];
					DWORD length = sizeof(buffer);
					GetComputerNameExA((COMPUTER_NAME_FORMAT)0, buffer, &length);
					computerName = buffer;
				#else
					computerName = ofSystem("hostname");
					ofStringReplace(computerName, "\n", "");
					ofStringReplace(computerName, ".local", "");
				#endif

				binaryName = ofFilePath::getBaseName(ofFilePath::getCurrentExePath());

				#ifdef TARGET_OF_IOS
				binaryName = "iOS App";
				#endif
			#else
				binaryName = "Unknown";
			#endif
		}

		
		if(doBroadcast){
			broadcastSender.setup( multicastIP, OFXREMOTEUI_BROADCAST_PORT ); //multicast @
			RLOG_NOTICE << "Broacasting my presence every " << OFXREMOTEUI_BORADCAST_INTERVAL << "sec at this multicast @ " << multicastIP << ":" << OFXREMOTEUI_BROADCAST_PORT ;
		}

		if(port_ == -1){ //if no port specified, pick a random one, but only the very first time we get launched!
			portIsSet = false;
			bool newVersion = true;
			if(exists){

				newVersion = s.getNumTags(string(OFXREMOTEUI_XML_ROOT_TAG)) > 0;
				if (newVersion){
					if( s.getNumTags(string(OFXREMOTEUI_XML_ROOT_TAG) + ":" + string(OFXREMOTEUI_XML_PORT_TAG)) > 0 ){
						port_ = s.getValue(string(OFXREMOTEUI_XML_ROOT_TAG) + ":" + string(OFXREMOTEUI_XML_PORT_TAG), 10000);
					}
				}else{
					if( s.getNumTags(string(OFXREMOTEUI_XML_PORT_TAG)) > 0 ){
						port_ = s.getValue(string(OFXREMOTEUI_XML_PORT_TAG), 10000);
					}
				}
			}
			if(port_ == -1){ //port still undefined, lets choose a port
				#ifdef OF_AVAILABLE
				ofSeedRandom();
				port_ = ofRandom(5000, 60000);
				#else
				srand (time(NULL));
				port_ = 5000 + rand()%55000;
				#endif
			}

		}else{
			portIsSet = true;
		}
		params.clear();
		updateInterval = updateInterval_;
		waitingForReply = false;
		avgTimeSinceLastReply = timeSinceLastReply = timeCounter = 0.0f;
		port = port_;
		RLOG_NOTICE << "Listening for commands at " << computerIP << ":" << port;
		oscReceiver.setup(port);
        
        #ifndef NO_RUI_WEB_INTERFACE
		if(!wsState.setup){
            setupWebSocket(port + 1);
			ofLogNotice() << "setting up ofxRemoteUIServer web GUI at http://" << computerIP << ":" + ofToString(port + 2);
            startWebServer(port + 2);
			wsState.setup = true;
		}
        #endif
    }

	//still get ui access despite being disabled
	#ifdef OF_AVAILABLE
	ofAddListener(ofEvents().exit, this, &ofxRemoteUIServer::_appExited, OF_EVENT_ORDER_BEFORE_APP); //to save to xml, disconnect, etc
	ofAddListener(ofEvents().keyPressed, this, &ofxRemoteUIServer::_keyPressed, OF_EVENT_ORDER_BEFORE_APP);
	ofAddListener(ofEvents().update, this, &ofxRemoteUIServer::_update, OF_EVENT_ORDER_BEFORE_APP);
	ofAddListener(ofEvents().draw, this, &ofxRemoteUIServer::_draw, OF_EVENT_ORDER_AFTER_APP + 110); //last thing to draw
	#endif

	setNewParamColor(1);
	setNewParamColorVariation(true);
	RUI_LOAD_FROM_XML(); //we load at setup time - all values are store even b4 they are defined in src!
	#ifdef OF_AVAILABLE
	loadBuiltInUiSettings();
	#endif

	#ifdef TARGET_OSX
	#ifdef RUI_ENABLE_QUERYSERVER
	if(oscQueryServer == nullptr){
		oscQueryServer = new OscQueryServerMgr();
		oscQueryServer->setup();
	}
	#endif
	#endif
}

#ifdef OF_AVAILABLE
std::string ofxRemoteUIServer::builtInUiSettingsPath(){
	const std::string name = "ofxRemoteUIOverlaySettings.json";
	return ofToDataPath(directoryPrefix.empty() ? "configs/" + name : getFinalPath(name), true);
}

void ofxRemoteUIServer::loadBuiltInUiSettings(){
	const auto path = builtInUiSettingsPath();
	ofFile file(path);
	if(!file.is_open()){
		if(ofFile::doesFileExist(path, false)){
			RLOG_WARNING << "Unable to read UI settings at " << path;
		}
		return;
	}

	const auto settings = ofJson::parse(file, nullptr, false);
	if(!settings.is_object()){
		RLOG_WARNING << "Invalid UI settings at " << path;
		return;
	}
	const auto scale = settings.find("fontScale");
	if(scale != settings.end() && scale->is_number()){
		const float multiplier = scale->get<float>();
		if(std::isfinite(multiplier) && multiplier > 0){
			builtInUiScaleMultiplier = multiplier;
			setBuiltInUiScale(baseBuiltInUiScale);
		}
	}
	const auto notifications = settings.find("notifications");
	if(notifications != settings.end() && notifications->is_boolean()){
		drawNotifications = notifications->get<bool>();
	}
}

void ofxRemoteUIServer::saveBuiltInUiSettings(){
	const of::filesystem::path path = builtInUiSettingsPath();
	std::error_code error;
	of::filesystem::create_directories(path.parent_path(), error);
	if(error){
		RLOG_WARNING << "Unable to create the UI settings directory at " << path.parent_path() << ": " << error.message();
		return;
	}

	const ofJson settings = {{"fontScale", builtInUiScaleMultiplier}, {"notifications", drawNotifications}};
	auto temporary = path;
	temporary += "." + ofToString(ofGetSystemTimeMicros()) + ".tmp";
	ofFile file(temporary, ofFile::WriteOnly);
	file << settings.dump(2) << '\n';
	file.close();
	if(file){
		of::filesystem::rename(temporary, path, error);
		if(!error) return;
	}

	RLOG_WARNING << "Unable to save UI settings at " << path;
	of::filesystem::remove(temporary, error);
}

void ofxRemoteUIServer::_appExited(ofEventArgs &e){
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	finishBuiltInImGui();
	#endif
	if(enabled){
		RLOG_NOTICE << "Closing ofxRemoteUIServer...";
		OFX_REMOTEUI_SERVER_CLOSE();		//stop the server
	}
	saveBuiltInUiSettings();
	if(!enabled) return;
	if(saveToXmlOnExit){
		RLOG_NOTICE << "Saving to XML on exit...";
		OFX_REMOTEUI_SERVER_SAVE_TO_XML();	//save values to XML
	}

	#ifdef TARGET_OSX
	#ifdef RUI_ENABLE_QUERYSERVER
	if(oscQueryServer){
		delete oscQueryServer;
	}
	#endif
	#endif
}


bool ofxRemoteUIServer::_keyPressed(ofKeyEventArgs &e){
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	if (!headlessMode && e.key == showInterfaceKey && e.hasModifier(OF_KEY_SHIFT)) {
		if (!e.isRepeat) {
			showBuiltInImGui = !showBuiltInImGui;
			if (showBuiltInImGui) {
				showUI = false;
				refreshPresetsCache();
			}
		}
		return false;
	}
	if (showBuiltInImGui) {
		if ((e.key == '+' || e.key == '-') && ImGui::GetCurrentContext() && !ImGui::GetIO().WantTextInput) {
			adjustBuiltInImGuiScale(e.key == '+' ? .1f : -.1f);
		}
		return false;
	}
	#endif

	if (showUI){
		switch(e.key){ //you can save current config from tab screen by pressing s

			case 's':
				saveToXML(OFXREMOTEUI_SETTINGS_FILENAME);
				onScreenNotifications.addNotification("SAVED CONFIG to default XML");
				break;

			case 'E': //e for export to older v
			case 'S':{
				bool saveInV1 = (e.key == 'E') ? true : false;
				bool groupIsSelected = false;
				string formatExt = string(saveInV1 ? "_v1" : "");
				string groupName;
				if (selectedItem >= 0){ //selection on params list
					dataMutex.lock();
					string key = orderedKeys[selectedItem];
					RemoteUIParam &p = params[key];
					if (p.type == REMOTEUI_PARAM_SPACER){
						groupIsSelected = true;
						groupName = p.group;
					}
					dataMutex.unlock();
				}
				string presetName = ofSystemTextBoxDialog(groupIsSelected ?
														  "Create a New Group Preset For " + groupName
														  :
														  "Create a New Global Preset" ,
														  "");

				presetName = cleanCharsForFileSystem(presetName); //remove weird chars
				if(presetName.size()){
					RemoteUIServerCallBackArg cbArg;
					if (groupIsSelected){
						saveGroupToXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + groupName + "/" + presetName + formatExt + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION, groupName, saveInV1);
						if(callBack) callBack(cbArg);
						cbArg.action = CLIENT_SAVED_GROUP_PRESET;
						cbArg.msg = presetName;
						cbArg.group = groupName;
						#ifdef OF_AVAILABLE
						ofNotifyEvent(clientAction, cbArg, this);
						onScreenNotifications.addNotification("SAVED PRESET '" + presetName + formatExt + ".xml' FOR GROUP '" + groupName + "'");
						#endif
					}else{
						if(verbose_) RLOG_NOTICE << "saving NEW preset: " << presetName ;
						saveToXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + formatExt + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION, saveInV1);
						cbArg.action = CLIENT_SAVED_PRESET;
						cbArg.msg = presetName;
						#ifdef OF_AVAILABLE
						onScreenNotifications.addNotification("SAVED PRESET to '" + getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + formatExt + ".xml'");
						ofNotifyEvent(clientAction, cbArg, this);
						#endif
						if(callBack) callBack(cbArg);
					}
					refreshPresetsCache();
				}
			}break;

			#ifndef NO_RUI_WEB_INTERFACE
			case 'c':{
				string url = ofToString(computerIP) + ":" + ofToString(webPort);
				string wsUrl = ofToString(computerIP) + ":" + ofToString(wsState.wsPort);
				ofLaunchBrowser("http://" + url + "?connect=" + wsUrl);
				}break;
			#endif

			case OF_KEY_DEL: {
				if (e.isRepeat) break;
				string groupName;
				string presetName;
				{
					std::lock_guard<std::recursive_mutex> lock(dataMutex);
					if (selectedItem == -1 && selectedPreset >= 0 && static_cast<size_t>(selectedPreset) < presetsCached.size()) {
						presetName = presetsCached[selectedPreset];
					} else {
						const auto key = orderedKeys.find(selectedItem);
						const auto param = key == orderedKeys.end() ? params.end() : params.find(key->second);
						if (param != params.end() && param->second.type == REMOTEUI_PARAM_SPACER) {
							groupName = param->second.group;
							const auto presets = groupPresetsCached.find(groupName);
							if (presets != groupPresetsCached.end() && selectedGroupPreset >= 0 &&
								static_cast<size_t>(selectedGroupPreset) < presets->second.size()) {
								presetName = presets->second[selectedGroupPreset];
							}
						}
					}
				}
				if (presetName.empty()) break;
				const auto path = groupName.empty() ? presetName : groupName + "/" + presetName;
				if (ofSystemTextBoxDialog("Delete preset '" + path + "'? Type its name to confirm.") == presetName) {
					deleteBuiltInPreset(presetName, groupName);
				}
			}break;

			case 'r':
				restoreAllParamsToInitialXML();
				onScreenNotifications.addNotification("RESET CONFIG TO SERVER-LAUNCH XML values");
				break;

			case 'l':{
				string p = getFinalPath(OFXREMOTEUI_SETTINGS_FILENAME);
				onScreenNotifications.addNotification("LOAD XML from " + p);
				loadFromXML(ofToDataPath(p));
				}break;

			case 'w': {
				std::lock_guard<std::recursive_mutex> lock(dataMutex);
				auto selected = orderedKeys.find(selectedItem);
				if (selected != orderedKeys.end()) {
					auto param = params.find(selected->second);
					if (param != params.end() && param->second.type != REMOTEUI_PARAM_SPACER) {
						const string &name = selected->second;
						if (std::find(paramsToWatch.begin(), paramsToWatch.end(), name) != paramsToWatch.end())
							removeParamWatch(name);
						else
							watchParamOnScreen(name);
					}
				}
			} break;

			case 'N': drawNotifications ^= true; break;
			case ' ': { //press spacebar to edit string fields! return didnt work well on windows
				if (selectedItem >= 0) { //selection on params list
					dataMutex.lock();
					string key = orderedKeys[selectedItem];
					RemoteUIParam & p = params[key];
					if (p.type == REMOTEUI_PARAM_STRING) {
						p.stringVal = ofSystemTextBoxDialog("Edit Value for '" + key + "' parameter:", p.stringVal);
						syncPointerToParam(key);
						pushParamsToClient();
						RemoteUIServerCallBackArg cbArg;
						cbArg.host = "localhost";
						cbArg.action = CLIENT_UPDATED_PARAM;
						cbArg.paramName = key;
						cbArg.param = p;  //copy the updated param to the callback arg
						#ifdef OF_AVAILABLE
						onScreenNotifications.addParamUpdate(key, cbArg.param, ofColor(p.r, p.g, p.b, p.a));
						ofNotifyEvent(clientAction, cbArg, this);
						#endif
						if (callBack) callBack(cbArg);
					}
					dataMutex.unlock();
				}
			}break;

			case OF_KEY_RETURN:
				dataMutex.lock();
				if(selectedItem == -1 && selectedPreset >= 0 && presetsCached.size()){ //global presets
					lastChosenPreset = presetsCached[selectedPreset];
					loadFromXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + lastChosenPreset + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION);
					syncAllPointersToParams();
					builtInClient.setAlpha(0);
					if(verbose_) RLOG_NOTICE << "setting preset: " << lastChosenPreset ;
					RemoteUIServerCallBackArg cbArg;
					cbArg.action = CLIENT_DID_SET_PRESET;
					cbArg.msg = lastChosenPreset;
					if(callBack) callBack(cbArg);
					#ifdef OF_AVAILABLE
					onScreenNotifications.addNotification("SET PRESET to '" + getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + lastChosenPreset + ".xml'");
					ofNotifyEvent(clientAction, cbArg, this);
					#endif
				}
				if (selectedItem >= 0){ //selection on params list
					string key = orderedKeys[selectedItem];
					RemoteUIParam & p = params[key];

					if(p.type == REMOTEUI_PARAM_SPACER && groupPresetsCached[p.group].size() > 0){
						string presetName = p.group + "/" + groupPresetsCached[p.group][selectedGroupPreset];
						loadFromXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION);
						syncAllPointersToParams();
						builtInClient.setAlpha(0);
						if(verbose_) RLOG_NOTICE << "setting preset: " << presetName ;
						RemoteUIServerCallBackArg cbArg;
						cbArg.action = CLIENT_DID_SET_GROUP_PRESET;
						cbArg.msg = p.group;
						if(callBack) callBack(cbArg);
						#ifdef OF_AVAILABLE
						ofNotifyEvent(clientAction, cbArg, this);
						onScreenNotifications.addNotification("SET '" + p.group  + "' GROUP TO '" + presetName + ".xml' PRESET");
						#endif
					} else if (p.type == REMOTEUI_PARAM_COLOR) {
						selectedColorComp++;
						if (selectedColorComp > 3) selectedColorComp = 0;
					}
				}
				dataMutex.unlock();
				break;

			case OF_KEY_DOWN:
			case OF_KEY_UP:{
				float skip = 1;
				if(ofGetKeyPressed(' ')) skip = 10;
				float sign = e.key == OF_KEY_DOWN ? 1.0 : -1.0;
				selectedGroupPreset = 0;
				builtInClient.setAlpha(1.0f);
				selectedItem += sign * skip;
				if(selectedItem < -1) selectedItem = orderedKeys.size() - 1;
				if(selectedItem >= orderedKeys.size()) selectedItem = -1; //presets menu >> selectedItem = -1, on top of all
				selectedGroupPreset = 0;
				}break;

			case '+':
			case '-': {
				const float current = builtInClient.getScale();
				const float next = e.key == '+' ? current + 0.1f : std::max(current - 0.1f, 0.5f);
				builtInUiScaleMultiplier = next / baseBuiltInUiScale;
				setBuiltInUiScale(baseBuiltInUiScale);
			} break;
			case '[': builtInClient.adjustColumnWidth(-20); break;
			case ']': builtInClient.adjustColumnWidth(20); break;
			case '.': builtInClient.scrollColumns(1); break;
			case ',': builtInClient.scrollColumns(-1); break;
			case OF_KEY_LEFT:
			case OF_KEY_RIGHT:{

				dataMutex.lock();
				float sign = e.key == OF_KEY_RIGHT ? 1.0 : -1.0;
				if(ofGetKeyPressed(' ')){ //hold spacebar to increment faster
					sign *= 10;					
				}
				if (selectedItem >= 0){ //params
					string key = orderedKeys[selectedItem];
					RemoteUIParam & p = params[key];
					if (p.type != REMOTEUI_PARAM_SPACER){
						builtInClient.setAlpha(0);
						if(p.readValueBinding) p.readValueBinding(p);
						switch (p.type) {
							case REMOTEUI_PARAM_FLOAT:
								p.floatVal += sign * (p.maxFloat - p.minFloat) * 0.0025;
								p.floatVal = ofClamp(p.floatVal, p.minFloat, p.maxFloat);
								break;
							case REMOTEUI_PARAM_ENUM:
							case REMOTEUI_PARAM_INT:
								p.intVal += sign;
								p.intVal = ofClamp(p.intVal, p.minInt, p.maxInt);
								break;
							case REMOTEUI_PARAM_BOOL:
								p.boolVal = !p.boolVal;
								break;
							case REMOTEUI_PARAM_COLOR:
								switch (selectedColorComp) {
									case 0: p.redVal += sign; break;
									case 1: p.greenVal += sign; break;
									case 2: p.blueVal += sign; break;
									case 3: p.alphaVal += sign; break;
								}
								break;
							default:
								break;
						}
						syncPointerToParam(key);
						pushParamsToClient();
						RemoteUIServerCallBackArg cbArg;
						cbArg.host = "localhost";
						cbArg.action =  CLIENT_UPDATED_PARAM;
						cbArg.paramName = key;
						cbArg.param = p;  //copy the updated param to the callback arg
						#ifdef OF_AVAILABLE
						onScreenNotifications.addParamUpdate(key, cbArg.param, ofColor(p.r, p.g, p.b, p.a));
						ofNotifyEvent(clientAction, cbArg, this);
						#endif
						if(callBack) callBack(cbArg);
					}else{ //in spacer! group time, cycle through group presets
						int numGroupPresets = groupPresetsCached[p.group].size();
						if(numGroupPresets > 0){
							selectedGroupPreset += sign;
							if (selectedGroupPreset < 0) selectedGroupPreset = numGroupPresets -1;
							if (selectedGroupPreset > numGroupPresets -1) selectedGroupPreset = 0;
						}
					}
				}else{ //presets!
					if (presetsCached.size()){
						selectedPreset += sign;
						int limit = presetsCached.size() - 1;
						if (selectedPreset > limit){
							selectedPreset = 0;
						}
						if (selectedPreset < 0){
							selectedPreset = limit;
						}
					}
				}
				dataMutex.unlock();
			}break;
		}
	}

	if(e.key == showInterfaceKey){
	 	toggleBuiltInClientUI();
		return true; //interrupt event chain
	}
	return showUI && e.key != OF_KEY_ESC;
}


void ofxRemoteUIServer::toggleBuiltInClientUI(){
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	if (showBuiltInImGui) {
		showBuiltInImGui = false;
		showUI = false;
		return;
	}
	#endif
	if (builtInClient.getAlpha() < 1.0f && showUI){
		builtInClient.setAlpha(1.0f);
		showUI = false;
	}else{
		showUI = !showUI;
	}

	if (showUI){
		builtInClient.setAlpha(1.0f);
		builtInClient.clearLayout();
		syncAllPointersToParams();
		refreshPresetsCache();
	}
}


void ofxRemoteUIServer::refreshPresetsCache(){

	//get all group presets
	groupPresetsCached.clear();
	dataMutex.lock();
	for( auto ii = params.begin(); ii != params.end(); ++ii ){
		if((*ii).second.type == REMOTEUI_PARAM_SPACER){
			groupPresetsCached[(*ii).second.group] = getAvailablePresetsForGroup((*ii).second.group);
		};
	}
	dataMutex.unlock();

	presetsCached = getAvailablePresets(true);

	if (selectedPreset < 0 || static_cast<size_t>(selectedPreset) >= presetsCached.size()){
		selectedPreset = 0;
	}
}

bool ofxRemoteUIServer::deleteBuiltInPreset(const string &name, const string &group){
	const auto path = getFinalPath(OFXREMOTEUI_PRESET_DIR) + (group.empty() ? "" : "/" + group);
	ofDirectory directory(path);
	directory.listDir();
	bool deleted = false;
	for (const auto &file : directory.getFiles()) {
		const auto extension = ofToLower(file.getExtension());
		if (file.isFile() && file.getBaseName() == name &&
			(extension == OFXREMOTEUI_PRESET_FILE_EXTENSION || extension == "xml")) {
			if (ofFile::removeFile(file.getAbsolutePath(), false)) deleted = true;
			else RLOG_ERROR << "Could not delete preset " << file.getAbsolutePath();
		}
	}
	if (!deleted) return false;

	refreshPresetsCache();
	selectedGroupPreset = 0;
	if (group.empty() && lastChosenPreset == name) lastChosenPreset.clear();
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	const auto selected = builtInImGuiSelectedPresets.find(group);
	if (selected != builtInImGuiSelectedPresets.end() && selected->second == name) builtInImGuiSelectedPresets.erase(selected);
	#endif
	const string preset = group.empty() ? name : group + "/" + name;
	onScreenNotifications.addNotification("DELETED PRESET '" + preset + "'");

	RemoteUIServerCallBackArg event;
	event.action = group.empty() ? CLIENT_DELETED_PRESET : CLIENT_DELETED_GROUP_PRESET;
	event.msg = name;
	event.group = group;
	ofNotifyEvent(clientAction, event, this);
	if (callBack) callBack(event);
	return true;
}

void ofxRemoteUIServer::startInBackgroundThread(){
	threadedUpdate = true;
	startThread();
}
#endif

void ofxRemoteUIServer::update(float dt){

	#ifdef OF_AVAILABLE
	if(!threadedUpdate){
		updateServer(dt);
	}
	builtInClient.update(ofGetLastFrameTime());
	#else
	updateServer(dt);
	#endif
}

#ifdef OF_AVAILABLE

#ifdef USE_OFX_FONTSTASH
void ofxRemoteUIServer::drawUiWithFontStash(const string &fontPath, float fontSize){
	builtInClient.drawUiWithFontStash(fontPath, fontSize, onScreenNotifications);
}
#endif

#ifdef USE_OFX_FONTSTASH2
void ofxRemoteUIServer::drawUiWithFontStash2(const string &fontPath, float fontSize){
	builtInClient.drawUiWithFontStash2(fontPath, fontSize, onScreenNotifications);
}
#endif

#ifdef USE_OFX_SLUG
void ofxRemoteUIServer::drawUiWithSlug(const string &fontPath, float fontSize){
	builtInClient.drawUiWithSlug(fontPath, fontSize, onScreenNotifications);
}
#endif

void ofxRemoteUIServer::drawUiWithBitmapFont(){
	builtInClient.drawUiWithBitmapFont(onScreenNotifications);
}

void ofxRemoteUIServer::threadedFunction(){

	while (isThreadRunning()) {
		updateServer(1./30.); //30 fps timebase
		ofSleepMillis(33);
	}
	if(verbose_) RLOG_NOTICE << "threadedFunction() ending" ;
}


void ofxRemoteUIServer::_draw(ofEventArgs &e){
	if(autoDraw){
		auto position = builtInClient.defaultNotificationPosition();
		draw(position.x, position.y);
	}
}

void ofxRemoteUIServer::_update(ofEventArgs &e){
	update(ofGetLastFrameTime());
}

void ofxRemoteUIServer::draw(int x, int y){
	if (headlessMode) return;
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	// Preserve saved settings even if the ImGui panel is never opened this run.
	if (ImGui::GetCurrentContext()) builtInImGuiScaleSetting();
	// Submit an empty frame after hiding a detached palette so ImGui can destroy its viewport.
	if (showBuiltInImGui || (builtInImGuiContext && builtInImGuiContext->Viewports.Size > 1)) {
		drawBuiltInImGui();
	}
	#endif
	if (!enabled) return;

	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	builtInClient.draw({
		showUI, showUIduringEdits, drawNotifications,
		selectedItem, selectedPreset, selectedGroupPreset, selectedColorComp,
		computerIP, port,
		#ifndef NO_RUI_WEB_INTERFACE
		webPort,
		#endif
		presetsCached, groupPresetsCached, orderedKeys, params, paramsToWatch, varWatches
	}, onScreenNotifications, x, y);
}

void ofxRemoteUIServer::setUiColumnWidth(int width){
	builtInClient.setColumnWidth(width);
}

void ofxRemoteUIServer::setBuiltInUiScale(float scale){
	const float scaled = scale * builtInUiScaleMultiplier;
	if(!std::isfinite(scaled) || scaled <= 0) return;
	baseBuiltInUiScale = scale;
	builtInClient.setScale(scaled, onScreenNotifications);
}

void ofxRemoteUIServer::setCustomScreenHeight(int height){
	builtInClient.setScreenHeight(height);
}

void ofxRemoteUIServer::setCustomScreenWidth(int width){
	builtInClient.setScreenWidth(width);
}

void ofxRemoteUIServer::setCustomDrawPos(int x, int y){
	builtInClient.setCustomDrawPos(x, y);
}

#endif

void ofxRemoteUIServer::handleBroadcast(){
	if(doBroadcast && userBroadcastPreference){
		if(broadcastTime > OFXREMOTEUI_BORADCAST_INTERVAL){
			broadcastTime = 0.0f;

			ofxOscMessage m;
			m.setAddress("/ofxRemoteUI");
			m.addIntArg(port); //0
			m.addStringArg(computerName); //1
			m.addStringArg(binaryName);	//2
			m.addIntArg(broadcastCount); // 3
			broadcastSender.sendMessage(m);
			broadcastCount++;
			if(broadcastCount == INT_MAX){
				broadcastCount = 0;
			}
		}
	}
}

void ofxRemoteUIServer::updateServer(float dt){

	#ifdef OF_AVAILABLE
	onScreenNotifications.update(dt);
	#endif

	if(!enabled) return;

	timeCounter += dt;
	broadcastTime += dt;
	timeSinceLastReply  += dt;

	if(readyToSend){
		if (timeCounter > updateInterval){
			timeCounter = 0.0f;
			//vector<string> changes = scanForUpdatedParamsAndSync(); //sends changed params to client
			//cout << "ofxRemoteUIServer: sent " << ofToString(changes.size()) << " updates to client" ;
			//sendUpdateForParamsInList(changes);
		}
	}

	//let everyone know I exist and which is my port, every now and then
	handleBroadcast();

	#ifndef NO_RUI_WEB_INTERFACE
    lock_guard<std::mutex> guard(wsState.wsMutex);
	#endif

	dataMutex.lock();

	while( oscReceiver.hasWaitingMessages()
		  #ifndef NO_RUI_WEB_INTERFACE
		  ||
		  wsState.messages.size()
			#endif
		  ){// check for waiting messages from client

		ofxOscMessage m;
		string remoteIP;
		#ifndef NO_RUI_WEB_INTERFACE
        if (!wsState.messages.empty()) {
            m = ofxOscMessage(wsState.messages.front());
			remoteIP = m.getRemoteHost();
            wsState.messages.pop_front();
        }else
		#endif
		{
            oscReceiver.getNextMessage(m);
			remoteIP = m.getRemoteHost();
            if (!readyToSend ){ // if not connected, connect to our friend so we can talk back
                connect(remoteIP, port + 1);
            }
        }

		DecodedMessage dm = decode(m);
		RemoteUIServerCallBackArg cbArg; // to notify our "delegate"
		cbArg.host = remoteIP;
		switch (dm.action) {

			case HELO_ACTION: //if client says hi, say hi back
				sendHELLO();
				cbArg.action = CLIENT_CONNECTED;
				if(callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("CONNECTED (" + cbArg.host +  ")!");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(verbose_) RLOG_VERBOSE << remoteIP << " says /HELO!";

				break;

			case REQUEST_ACTION:{ //send all params to client
				if(verbose_) RLOG_VERBOSE << remoteIP << " sends /REQU!";
				const bool reliable = m.getNumArgs() > 0 && m.getArgType(0) == OFXOSC_TYPE_STRING && m.getArgAsString(0) == "ACK1";
				if (reliable) {
					scanForUpdatedParamsAndSync();
					syncAllParamsToPointers();
					syncParams = getAllParamNamesList();
					syncUnacknowledged = std::set<std::string>(syncParams.begin(), syncParams.end());
					syncToken = syncToken == INT_MAX ? 1 : syncToken + 1;
					syncCursor = 0;
					syncSendDelayRemaining = 0.f;
					syncRetryPending = false;
					syncRetryCount = 0;
					syncClientIP = remoteIP;
					syncAwaitingAck = true;
				} else {
					syncAwaitingAck = false;
					pushParamsToClient();
				}
				sendWatchList();
				sentParamsToClient = true;
				}break;

			case SYNC_ACK_ACTION: {
				if (syncAwaitingAck && remoteIP == syncClientIP && m.getNumArgs() == 2 &&
					m.getArgType(0) == OFXOSC_TYPE_INT32 && m.getArgType(1) == OFXOSC_TYPE_STRING &&
					m.getArgAsInt32(0) == syncToken) {
					const string name = m.getArgAsString(1);
					if (name.empty()) {
						if (syncUnacknowledged.empty()) syncAwaitingAck = false;
					} else syncUnacknowledged.erase(name);
				}
			} break;

			case WATCH_SET_ACTION: {
				if (m.getNumArgs() == 2 && m.getArgType(0) == OFXOSC_TYPE_STRING && m.getArgType(1) == OFXOSC_TYPE_INT32) {
					const string name = m.getArgAsString(0);
					if (params.find(name) != params.end() && params[name].type != REMOTEUI_PARAM_SPACER) {
						if (m.getArgAsInt32(1)) watchParamOnScreen(name);
						else removeParamWatch(name);
					}
				}
				sendWatchList();
			} break;

			case WATCH_LIST_ACTION: sendWatchList(); break;
			case WATCH_CLEAR_ACTION: removeAllParamWatches(); break;

			case SEND_PARAM_ACTION:{ //client is sending us an updated val
				if(verbose_) RLOG_VERBOSE << remoteIP << " sends SEND!";
				auto it = params.find(dm.paramName);
				if(it != params.end()){ //ignore param updates that talk about params we dont know about
					updateParamFromDecodedMessage(m, dm);
					cbArg.action = CLIENT_UPDATED_PARAM;
					cbArg.paramName = dm.paramName;
					cbArg.param = params[dm.paramName];  //copy the updated param to the callbakc arg
					cbArg.group = cbArg.param.group;
					if(callBack) callBack(cbArg);
					#ifdef OF_AVAILABLE
					RemoteUIParam & p = params[dm.paramName];
					onScreenNotifications.addParamUpdate(dm.paramName, p,
														 ofColor(p.r, p.g, p.b, p.a),
														 p.type == REMOTEUI_PARAM_COLOR ?
														 ofColor(p.redVal, p.greenVal, p.blueVal, p.alphaVal):
														 ofColor(0,0,0,0)
														 );
					ofNotifyEvent(clientAction, cbArg, this);
					#endif
				}else{
					RLOG_WARNING << "ignore param update msg, as \"" << dm.paramName << "\" is not a param we know about!";
				}
				}
				break;

			case SLIDER_RELEASED_ACTION: {
				if (m.getNumArgs() != 1 || m.getArgType(0) != OFXOSC_TYPE_STRING) break;
				const std::string name = m.getArgAsString(0);
				auto it = params.find(name);
				if (it == params.end() || (it->second.type != REMOTEUI_PARAM_FLOAT && it->second.type != REMOTEUI_PARAM_INT)) break;
				cbArg.action = CLIENT_RELEASED_SLIDER;
				cbArg.paramName = name;
				cbArg.param = it->second;
				cbArg.group = it->second.group;
				if (callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
			} break;

			case CIAO_ACTION:{
				syncAwaitingAck = false;
				sendCIAO(); //TODO !!!!!!!! this was only sent when !ws
				cbArg.action = CLIENT_DISCONNECTED;
				if(callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("DISCONNECTED (" + cbArg.host +  ")!");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				clearOscReceiverMsgQueue();
				readyToSend = false;
				if(verbose_) RLOG_VERBOSE << remoteIP << " says /CIAO!" ;
			}break;

			case TEST_ACTION: // we got a request from client, lets bounce back asap.
				sendTEST();
				break;

			case PRESET_LIST_ACTION: //client wants us to send a list of all available presets
				presetNames = getAvailablePresets();
				if (presetNames.size() == 0){
					presetNames.emplace_back(OFXREMOTEUI_NO_PRESETS);
				}
				sendPREL(presetNames);
				break;

			case SET_PRESET_ACTION:{ // client wants to set a preset
				string presetName = cleanCharsForFileSystem(m.getArgAsString(0));
				vector<string> missingParams = loadFromXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION);
				sendSETP(presetName);
				sendMISP(missingParams);
				cbArg.action = CLIENT_DID_SET_PRESET;
				cbArg.msg = presetName;
				if(callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("SET PRESET to '" + getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + ".xml'");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(verbose_) RLOG_NOTICE << "setting preset: " << presetName ;
			}break;

			case SAVE_PRESET_ACTION:{ //client wants to save current xml as a new preset
				string presetName = cleanCharsForFileSystem(m.getArgAsString(0));
				saveToXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION);
				sendSAVP(presetName);
				cbArg.action = CLIENT_SAVED_PRESET;
				cbArg.msg = presetName;
				if(callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("SAVED PRESET to '" + getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + ".xml'");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(verbose_) RLOG_NOTICE << "saving NEW preset: " << presetName ;
			}break;

			case DELETE_PRESET_ACTION:{
				string presetName = cleanCharsForFileSystem(m.getArgAsString(0));
				deletePreset(presetName);
				sendDELP(presetName);
				cbArg.action = CLIENT_DELETED_PRESET;
				cbArg.msg = presetName;
				if(callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("DELETED PRESET '" + getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + presetName + ".xml'");
				ofNotifyEvent(clientAction, cbArg, this);
				if(verbose_) RLOG_NOTICE << "DELETE preset: " << presetName ;
				#endif
			}break;

			case SAVE_CURRENT_STATE_ACTION:{
				saveToXML(OFXREMOTEUI_SETTINGS_FILENAME);
				cbArg.action = CLIENT_SAVED_STATE;
				if(callBack) callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("SAVED CONFIG to default XML");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				sendSAVE(true);
				if(verbose_) RLOG_NOTICE << "SAVE CURRENT PARAMS TO DEFAULT XML: " ;
			}break;

			case RESET_TO_XML_ACTION:{
				restoreAllParamsToInitialXML();
				sendRESX(true);
				cbArg.action = CLIENT_DID_RESET_TO_XML;
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("RESET CONFIG TO SERVER-LAUNCH XML values");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(callBack)callBack(cbArg);
				if(verbose_) RLOG_NOTICE << "RESET TO XML: " ;
			}break;

			case RESET_TO_DEFAULTS_ACTION:{
				cbArg.action = CLIENT_DID_RESET_TO_DEFAULTS;
				restoreAllParamsToDefaultValues();
				sendRESD(true);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("RESET CONFIG TO DEFAULTS (source defined values)");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(callBack)callBack(cbArg);
				if(verbose_) RLOG_NOTICE << "RESET TO DEFAULTS: " ;
			}break;

			case SET_GROUP_PRESET_ACTION:{ // client wants to set a preset for a group
				string presetName = cleanCharsForFileSystem(m.getArgAsString(0));
				string groupName = cleanCharsForFileSystem(m.getArgAsString(1));
				vector<string> missingParams = loadFromXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + groupName + "/" + presetName + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION);
				vector<string> filtered;
				for(int i = 0; i < missingParams.size(); i++){
					if ( params[ missingParams[i] ].group == groupName ){
						filtered.emplace_back(missingParams[i]);
					}
				}
				sendSETp(presetName, groupName);
				sendMISP(filtered);
				cbArg.action = CLIENT_DID_SET_GROUP_PRESET;
				cbArg.msg = presetName;
				cbArg.group = groupName;
				if(callBack)callBack(cbArg);
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("SET '" + groupName + "' GROUP TO '" + presetName + ".xml' PRESET");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(verbose_) RLOG_NOTICE << "setting preset group: " << groupName << "/" <<presetName ;
			}break;

			case SAVE_GROUP_PRESET_ACTION:{ //client wants to save current xml as a new preset
				string presetName = cleanCharsForFileSystem(m.getArgAsString(0));
				string groupName = cleanCharsForFileSystem(m.getArgAsString(1));
				saveGroupToXML(string(OFXREMOTEUI_PRESET_DIR) + "/" + groupName + "/" + presetName + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION, groupName);
				sendSAVp(presetName, groupName);
				cbArg.action = CLIENT_SAVED_GROUP_PRESET;
				cbArg.msg = presetName;
				cbArg.group = groupName;
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("SAVED PRESET '" + presetName + ".xml' FOR GROUP '" + groupName + "'");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(callBack) callBack(cbArg);
				if(verbose_) RLOG_NOTICE << "saving NEW preset: " << presetName ;
			}break;

			case REMOVE_PARAM:{
				if(verbose_) RLOG_NOTICE << "client confirms that it removed param named: " << dm.paramName;
			}

			case DELETE_GROUP_PRESET_ACTION:{
				string presetName = cleanCharsForFileSystem(m.getArgAsString(0));
				string groupName = cleanCharsForFileSystem(m.getArgAsString(1));
				deletePreset(presetName, groupName);
				sendDELp(presetName, groupName);
				cbArg.action = CLIENT_DELETED_GROUP_PRESET;
				cbArg.msg = presetName;
				cbArg.group = groupName;
				#ifdef OF_AVAILABLE
				onScreenNotifications.addNotification("DELETED PRESET '" + presetName + ".xml' FOR GROUP'" + groupName + "'");
				ofNotifyEvent(clientAction, cbArg, this);
				#endif
				if(callBack)callBack(cbArg);
				if(verbose_) RLOG_NOTICE << "DELETE preset: " << presetName ;
			}break;
			default:
				RLOG_ERROR << "updateServer >> ERR!"; break;
		}
	}

	// Send small batches and retry unacknowledged entries, including the completion message.
	if (syncAwaitingAck && readyToSend) {
		syncSendDelayRemaining -= dt;
		if (syncSendDelayRemaining <= 0.f) {
			syncSendDelayRemaining = ofxRemoteUISyncSettings::batchIntervalSeconds;
			if (syncRetryPending && !syncUnacknowledged.empty()) {
				++syncRetryCount;
				RLOG_WARNING << "Parameter sync retry " << syncRetryCount << ": " << syncUnacknowledged.size()
					<< " parameters still unacknowledged (data or acknowledgements may have been lost or delayed)";
			}
			syncRetryPending = false;
			ofxOscMessage marker;
			marker.setAddress("/REQU");
			marker.addStringArg("ACK1_BEGIN");
			marker.addIntArg(syncToken);
			marker.addIntArg(static_cast<int>(syncParams.size()));
			marker.addIntArg(syncRetryCount);
			marker.addIntArg(static_cast<int>(syncUnacknowledged.size()));
			sendMessage(marker);
			if (!syncUnacknowledged.empty()) {
				int sent = 0;
				while (syncCursor < syncParams.size() && sent < ofxRemoteUISyncSettings::maxParametersPerBatch) {
					const int index = static_cast<int>(syncCursor);
					const string &name = syncParams[syncCursor++];
					auto it = params.find(name);
					if (syncUnacknowledged.count(name) && it != params.end()) { sendParam(name, it->second, syncToken, index); ++sent; }
				}
				if (syncCursor == syncParams.size()) {
					syncCursor = 0;
					syncSendDelayRemaining = ofxRemoteUISyncSettings::retryIntervalSeconds;
					syncRetryPending = true;
				}
			} else {
				ofxOscMessage done;
				done.setAddress("/REQU");
				done.addStringArg("ACK1_END");
				done.addIntArg(syncToken);
				sendMessage(done);
				syncSendDelayRemaining = ofxRemoteUISyncSettings::retryIntervalSeconds;
			}
		}
	}

	// Send parameters registered since the last sync, once the acknowledged sync is complete.
	if(sentParamsToClient && readyToSend && !syncAwaitingAck && !pendingParamsToSend.empty()){
		bool didSendSome = false;
		for(const auto &pName : pendingParamsToSend){
			if(paramsSentOverOsc.find(pName) == paramsSentOverOsc.end()){
				sendParam(pName, params.at(pName));
				didSendSome = true;
			}
		}
		// Keep failed sends pending; a full sync may already have sent other entries.
		pendingParamsToSend.erase(std::remove_if(pendingParamsToSend.begin(), pendingParamsToSend.end(),
			[this](const string &name){ return paramsSentOverOsc.find(name) != paramsSentOverOsc.end(); }), pendingParamsToSend.end());
		if(didSendSome) sendREQU(true);
	}
	dataMutex.unlock();
}


void ofxRemoteUIServer::deletePreset(const string &name, const string &group){
	#ifdef OF_AVAILABLE
	if (group == ""){ //global preset
		string path = getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + name + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
		ofFile::removeFile(path);
	}else{
		string path = getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + group + "/" + name + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
		ofFile::removeFile(path);
	}
	#else //FIXME: this wont work, relative path
	string file = getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + name + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
	if (group != "") file = getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + group + "/" + name + "." + OFXREMOTEUI_PRESET_FILE_EXTENSION;
	remove( file.c_str() );
	#endif
}


vector<string> ofxRemoteUIServer::getAvailablePresets(bool onlyGlobal){

	vector<string> presets;

	#ifdef OF_AVAILABLE
	ofDirectory dir;
	dir.listDir(ofToDataPath(getFinalPath(OFXREMOTEUI_PRESET_DIR)));
	vector<ofFile> files = dir.getFiles();
	for(int i = 0; i < files.size(); i++){
		string fileName = files[i].getFileName();
		string extension = files[i].getExtension();
		std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
		if (files[i].isFile() && (extension == "xml" || extension == OFXREMOTEUI_PRESET_FILE_EXTENSION)){
			string presetName = fileName.substr(0, fileName.size()-4);
			presets.emplace_back(presetName);
		}
		if (files[i].isDirectory() && !onlyGlobal){
			ofDirectory dir2;
			dir2.listDir( ofToDataPath( getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + fileName) );
			vector<ofFile> files2 = dir2.getFiles();
			for(int j = 0; j < files2.size(); j++){
				string fileName2 = files2[j].getFileName();
				string extension2 = files2[j].getExtension();
				std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
				if (files2[j].isFile() && (extension2 == "xml" || extension2 == OFXREMOTEUI_PRESET_FILE_EXTENSION)){
					string presetName2 = fileName2.substr(0, fileName2.size()-4);
					presets.emplace_back(fileName + "/" + presetName2);
				}
			}
		}
	}
	#else
	DIR *dir2;
	struct dirent *ent;
	if ((dir2 = opendir(getFinalPath(OFXREMOTEUI_PRESET_DIR).c_str() )) != NULL) {
		while ((ent = readdir (dir2)) != NULL) {
			string fileName = ent->d_name;
			auto dot = fileName.find_last_of('.');
			if (dot != string::npos && dot != 0 && fileName.substr(dot + 1) == OFXREMOTEUI_PRESET_FILE_EXTENSION){
				string presetName = fileName.substr(0, fileName.size()-4);
				presets.emplace_back(presetName);
			}
		}
		closedir(dir2);
	}
	#endif
	return presets;
}

vector<string>	ofxRemoteUIServer::getAvailablePresetsForGroup(const string &group){

	vector<string> presets;

	#ifdef OF_AVAILABLE
	ofDirectory dir;
	string path = ofToDataPath(getFinalPath(OFXREMOTEUI_PRESET_DIR) + "/" + group );
	if(ofDirectory::doesDirectoryExist(path)){
		dir.listDir(path);
		vector<ofFile> files = dir.getFiles();
		for(int i = 0; i < files.size(); i++){
			string fileName = files[i].getFileName();
			string extension = files[i].getExtension();
			std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
			if (files[i].isFile() && (extension == "xml" || extension == OFXREMOTEUI_PRESET_FILE_EXTENSION)){
				string presetName = fileName.substr(0, fileName.size()-4);
				presets.emplace_back(presetName);
			}
		}
	}
	#endif
	return presets;
}


void ofxRemoteUIServer::setColorForParam(RemoteUIParam &p, ofColor c){

	if (c.a > 0){ //if user supplied a color, override the setColor
		p.setBgColor(c);
	}else{
		if (colorSet){
			p.setBgColor(paramColorCurrentVariation);
		}
	}
}

void ofxRemoteUIServer::sendWatchList(){
	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	if (!readyToSend) return;
	ofxOscMessage m;
	m.setAddress("/WATL");
	for (const auto &name : paramsToWatch) m.addStringArg(name);
	sendMessage(m);
}

void ofxRemoteUIServer::watchParamOnScreen(const string &paramName){
	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	auto it = params.find(paramName);
	if (it == params.end() || it->second.type == REMOTEUI_PARAM_SPACER) return;
	if (std::find(paramsToWatch.begin(), paramsToWatch.end(), paramName) == paramsToWatch.end()) {
		paramsToWatch.emplace_back(paramName);
		sendWatchList();
	}
}

void ofxRemoteUIServer::removeParamWatch(const string &paramName){
	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	auto it = std::find(paramsToWatch.begin(), paramsToWatch.end(), paramName);
	if (it != paramsToWatch.end()) {
		paramsToWatch.erase(it);
		onScreenNotifications.removeParamWatch(paramName);
		sendWatchList();
	}
}

void ofxRemoteUIServer::removeAllParamWatches(){
	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	paramsToWatch.clear();
	onScreenNotifications.removeAllParamWatches();
	sendWatchList();
}

bool ofxRemoteUIServer::addParamToDB(RemoteUIParam p, const string &thisParamName){
	std::lock_guard<std::recursive_mutex> lock(dataMutex);

	if(p.type != REMOTEUI_PARAM_SPACER && params.size() == 0){ //adding first param! and its not spacer!
		upcomingGroup = OFXREMOTEUI_DEFAULT_PARAM_GROUP;
		newColorInGroupCounter = 1;
		addSpacer(OFXREMOTEUI_DEFAULT_PARAM_GROUP);
	}

	if(params.find(thisParamName) != params.end()){
		lastAddedParam.clear();
		RLOG_ERROR << "Cannot share parameter '" << thisParamName << "': that name is already registered. Keeping the existing parameter.";
		return false;
	}
	if(p.readValueBinding) p.readValueBinding(p);
	if(!ofxRemoteUI::addParamToDB(p, thisParamName)){
		lastAddedParam.clear();
		return false;
	}
	pendingParamsToSend.push_back(thisParamName);
	if(p.floatValAddr) *p.floatValAddr = p.floatVal;
	if(p.intValAddr) *p.intValAddr = p.intVal;

	if(loadedFromXML){
		auto it = params_removed.find(thisParamName);
		if(it != params_removed.end()){
			RemoteUIParam & pRem = params_removed[thisParamName];
			RemoteUIParam & xmlP = paramsFromXML[thisParamName];
			RemoteUIParam & srcP = params[thisParamName];
			if(pRem.type == srcP.type){
				switch (pRem.type) {
					case REMOTEUI_PARAM_FLOAT:
						if (srcP.writeValueBinding){
							srcP.floatVal = loadFromXmlClampsToValidRange
								? ofClamp(pRem.floatVal, srcP.minFloat, srcP.maxFloat)
								: pRem.floatVal;
						}
						if (srcP.floatValAddr){
							*(srcP.floatValAddr) = srcP.floatVal = pRem.floatVal;
							xmlP.floatValAddr = pRem.floatValAddr = srcP.floatValAddr;
						}
						xmlP.minFloat = srcP.minFloat; //the xml doesnt store ranges, but the param we are adding does! so we copy the other way in this case
						xmlP.maxFloat = srcP.maxFloat;
						break;
					case REMOTEUI_PARAM_ENUM:
					case REMOTEUI_PARAM_INT:
						if (srcP.writeValueBinding){
							srcP.intVal = loadFromXmlClampsToValidRange
								? ofClamp(pRem.intVal, srcP.minInt, srcP.maxInt)
								: pRem.intVal;
						}
						if (srcP.intValAddr){
							*(srcP.intValAddr) = srcP.intVal = pRem.intVal;
							xmlP.intValAddr = pRem.intValAddr = srcP.intValAddr;
						}
						xmlP.maxInt = srcP.maxInt;
						xmlP.minInt = srcP.minInt;
						xmlP.enumList = srcP.enumList;
						break;

					case REMOTEUI_PARAM_COLOR:
						if (srcP.redValAddr){
							*srcP.redValAddr = srcP.redVal = pRem.redVal;
							*(srcP.redValAddr+1) = srcP.greenVal = pRem.greenVal;
							*(srcP.redValAddr+2) = srcP.blueVal = pRem.blueVal;
							*(srcP.redValAddr+3) = srcP.alphaVal = pRem.alphaVal;
							pRem.redValAddr = srcP.redValAddr;
						}break;

					case REMOTEUI_PARAM_BOOL:
						if (srcP.writeValueBinding) srcP.boolVal = pRem.boolVal;
						if (srcP.boolValAddr){
							pRem.boolValAddr = srcP.boolValAddr;
							*srcP.boolValAddr = srcP.boolVal = pRem.boolVal;
						}break;

					case REMOTEUI_PARAM_SPACER:
					case REMOTEUI_PARAM_STRING:
						if (srcP.stringValAddr){
							*srcP.stringValAddr = srcP.stringVal = pRem.stringVal;
							pRem.stringValAddr = srcP.stringValAddr;
						}break;
					default: break;
				}
				if(srcP.writeValueBinding){
					srcP.applyValueBinding();
					xmlP.floatVal = srcP.floatVal;
					xmlP.intVal = srcP.intVal;
					xmlP.boolVal = srcP.boolVal;
				}
				xmlP.r = srcP.r;
				xmlP.g = srcP.g;
				xmlP.b = srcP.b;
				xmlP.a = srcP.a;
				pRem.group = xmlP.group = srcP.group;
				if (verbose_) RLOG_NOTICE << "Updating value of param \"" << thisParamName << "\" according to the previously loaded XML!";
			}
		}
	}
	#ifdef RUI_HAS_BUILT_IN_IMGUI
	if (p.type != REMOTEUI_PARAM_SPACER && p.type != REMOTEUI_PARAM_UNKNOWN) {
		auto live = params.at(thisParamName);
		readParamValue(live);
		builtInImGuiLaunchValues[thisParamName] = builtInImGuiSnapshot(live);
	}
	#endif
	lastAddedParam = thisParamName;
	return true;
}


void ofxRemoteUIServer::setDescriptionForLastAddedParam(const string & description){
	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	bool ok = false;
	if(lastAddedParam.size()){
		auto it = params.find(lastAddedParam);
		if(it != params.end()){
			params[lastAddedParam].description = description;
			ok = true;
		}
	}
	if(!ok){
		RLOG_ERROR << "can't set description to last defined param! no last defined param!";
	}
}


void ofxRemoteUIServer::addSpacer(const string &title){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_SPACER;
	p.stringVal = title;
	p.r = paramColor.r;
	p.g = paramColor.g;
	p.b = paramColor.b;
	p.group = upcomingGroup; //to ignore those in the client app later when grouping
	p.a = 255; //spacer has full alpha
	if(!addParamToDB(p, title)) return;
	if(verbose_) RLOG_NOTICE << "Adding Group '" << title << "' ######################################" ;
}


namespace {

template<typename T>
void bindParamValue(RemoteUIParam &p, T RemoteUIParam::*value,
					const std::function<T()> &getter, const std::function<void(T)> &setter){
	p.readValueBinding = [getter, value](RemoteUIParam &param){
		param.*value = getter();
	};
	p.writeValueBinding = [getter, setter, value](RemoteUIParam &param){
		T current = getter();
		if(param.*value != current){
			setter(param.*value);
			current = getter();
		}
		param.*value = current;
	};
}

} // namespace

bool ofxRemoteUIServer::registerBoundParam(const string &name, RemoteUIParam &p, ofColor color){
	p.group = upcomingGroup;
	setColorForParam(p, color);
	return addParamToDB(std::move(p), name);
}

bool ofxRemoteUIServer::shareBoundParam(const string &name, std::function<float()> getter,
								  std::function<void(float)> setter, float min, float max, ofColor color){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_FLOAT;
	p.minFloat = min;
	p.maxFloat = max;
	bindParamValue(p, &RemoteUIParam::floatVal, getter, setter);
	return registerBoundParam(name, p, color);
}

bool ofxRemoteUIServer::shareBoundParam(const string &name, std::function<int()> getter,
								  std::function<void(int)> setter, int min, int max, ofColor color){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_INT;
	p.minInt = min;
	p.maxInt = max;
	bindParamValue(p, &RemoteUIParam::intVal, getter, setter);
	return registerBoundParam(name, p, color);
}

bool ofxRemoteUIServer::shareParam(const string &name, std::function<bool()> getter,
								  std::function<void(bool)> setter, ofColor color){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_BOOL;
	bindParamValue(p, &RemoteUIParam::boolVal, getter, setter);
	return registerBoundParam(name, p, color);
}

template<typename Value>
bool ofxRemoteUIServer::replaceParamBinding(const string &name, RemoteUIParamType type,
										   Value RemoteUIParam::*value, Value* RemoteUIParam::*address,
										   const std::function<Value()> &getter,
										   const std::function<void(Value)> &setter){
	if(!getter || !setter) return false;

	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	auto current = params.find(name);
	auto original = paramsFromCode.find(name);
	if(current == params.end() || original == paramsFromCode.end() ||
	   current->second.type != type || original->second.type != type){
		return false;
	}

	RemoteUIParam replacement = current->second;
	replacement.*address = nullptr;
	bindParamValue(replacement, value, getter, setter);
	replacement.readValueBinding(replacement);

	// Reset to defaults reinstalls the original record. Update its binding but keep its value.
	RemoteUIParam defaults = original->second;
	defaults.*address = nullptr;
	defaults.readValueBinding = replacement.readValueBinding;
	defaults.writeValueBinding = replacement.writeValueBinding;
	current->second = std::move(replacement);
	original->second = std::move(defaults);

	// XML snapshots only need their stored values for resets and saving.
	auto clearSnapshotBinding = [&](std::unordered_map<std::string, RemoteUIParam> &snapshots){
		auto found = snapshots.find(name);
		if(found != snapshots.end() && found->second.type == type){
			found->second.*address = nullptr;
			found->second.readValueBinding = nullptr;
			found->second.writeValueBinding = nullptr;
		}
	};
	clearSnapshotBinding(paramsFromXML);
	clearSnapshotBinding(params_removed);
	return true;
}

bool ofxRemoteUIServer::setParamBindingImpl(const string &name, const std::function<float()> &getter,
										   const std::function<void(float)> &setter){
	return replaceParamBinding(name, REMOTEUI_PARAM_FLOAT, &RemoteUIParam::floatVal, &RemoteUIParam::floatValAddr, getter, setter);
}

bool ofxRemoteUIServer::setParamBindingImpl(const string &name, const std::function<int()> &getter,
										   const std::function<void(int)> &setter){
	return replaceParamBinding(name, REMOTEUI_PARAM_INT, &RemoteUIParam::intVal, &RemoteUIParam::intValAddr, getter, setter);
}

bool ofxRemoteUIServer::setParamBindingImpl(const string &name, const std::function<bool()> &getter,
										   const std::function<void(bool)> &setter){
	return replaceParamBinding(name, REMOTEUI_PARAM_BOOL, &RemoteUIParam::boolVal, &RemoteUIParam::boolValAddr, getter, setter);
}

bool ofxRemoteUIServer::shareParam(const string &paramName, float* param, float min, float max, ofColor c){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_FLOAT;
	p.floatValAddr = param;
	p.maxFloat = max;
	p.minFloat = min;
	p.floatVal = ofClamp(isnan(*param) ? 0.0f : *param, min, max);
	p.group = upcomingGroup;
	setColorForParam(p, c);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing Float Param '" << paramName << "'" ;
	return true;
}


bool ofxRemoteUIServer::shareParam(const string &paramName, bool* param, ofColor c, int nothingUseful ){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_BOOL;
	p.boolValAddr = param;
	p.boolVal = *param;
	p.group = upcomingGroup;
	setColorForParam(p, c);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing Bool Param '" << paramName << "'" ;
	return true;
}


bool ofxRemoteUIServer::shareParam(const string &paramName, int* param, int min, int max, ofColor c ){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_INT;
	p.intValAddr = param;
	p.maxInt = max;
	p.minInt = min;
	p.group = upcomingGroup;
	setColorForParam(p, c);
	p.intVal = ofClamp(*param, min, max);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing Int Param '" << paramName << "'" ;
	return true;
}

bool ofxRemoteUIServer::shareParam(const string &paramName, int* param, int min, int max, const vector<string> &names, ofColor c ){
	if (names.size() != max - min + 1){
		RLOG_ERROR << "Error sharing enum param '" << paramName << "': Number of supplied strings doesnt match enum range!";
	}
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_ENUM;
	p.intValAddr = param;
	p.maxInt = max;
	p.minInt = min;
	p.enumList = names;
	p.group = upcomingGroup;
	setColorForParam(p, c);
	p.intVal = ofClamp(*param, min, max);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing Enum Param '" << paramName << "'" ;
	return true;
}

bool ofxRemoteUIServer::shareParam(const string &paramName, int* param, int min, int max, string* names, ofColor c ){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_ENUM;
	p.intValAddr = param;
	p.maxInt = max;
	p.minInt = min;
	vector<string> list;
	for(int i = min; i <= max; i++){
		list.emplace_back(names[i - min]);
	}
	p.enumList = list;
	p.group = upcomingGroup;
	setColorForParam(p, c);
	p.intVal = ofClamp(*param, min, max);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing Enum Param '" << paramName << "'" ;
	return true;
}



bool ofxRemoteUIServer::shareParam(string paramName, string* param, ofColor c, int nothingUseful ){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_STRING;
	p.stringValAddr = param;
	p.stringVal = *param;
	p.group = upcomingGroup;
	setColorForParam(p, c);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing String Param '" << paramName << "'";
	return true;
}

bool ofxRemoteUIServer::shareParam(const string &paramName, unsigned char* param, ofColor bgColor, int nothingUseful){
	RemoteUIParam p;
	p.type = REMOTEUI_PARAM_COLOR;
	p.redValAddr = param;
	p.redVal = param[0];
	p.greenVal = param[1];
	p.blueVal = param[2];
	p.alphaVal = param[3];
	p.group = upcomingGroup;
	setColorForParam(p, bgColor);
	if(!addParamToDB(std::move(p), paramName)) return false;
	if(verbose_) RLOG_NOTICE << "Sharing Color Param '" << paramName << "'";
	return true;
}


void ofxRemoteUIServer::connect(const string &ipAddress, int port){
	avgTimeSinceLastReply = timeSinceLastReply = timeCounter = 0.0f;
	waitingForReply = false;
	//params.clear();
	oscSender.setup(ipAddress, port);
	readyToSend = true;
}

void ofxRemoteUIServer::sendLogToClient(const char* format, ...){

	if (strlen(format) >= 1024) {
		RLOG_ERROR << "log string must be under 1024 chars" << endl;
		return;
	}
	char line[1024];
	va_list args;
	va_start(args, format);
	vsprintf(line, format,  args);
	sendLogToClient(string(line));
}

void ofxRemoteUIServer::sendLogToClient(const string & message){
	if(readyToSend){
		ofxOscMessage m;
		m.setAddress("/LOG_");
		m.addStringArg(message);
		try{
			sendMessage(m);
		}catch(std::exception & e){
			RLOG_ERROR << "Exception sendLogToClient " << e.what() ;
		}
	}
	RLOG_WARNING << "RUI_LOG(" + message + ")";
	onScreenNotifications.addLogLine(message, true);
}


void ofxRemoteUIServer::saveToXMLv1(string fileName){

	dataMutex.lock();
	saveSettingsBackup(); //every time , before we save

#ifdef OF_AVAILABLE
	fileName = getFinalPath(fileName);
#endif

	RLOG_NOTICE << "Saving to XML (using the OLD FORMAT) '" << fileName << "'" ;
	ofxXmlSettings s;
	s.loadFile(fileName);
	if(clearXmlOnSaving){
		s.clear();
	}
	if (s.getNumTags(OFXREMOTEUI_XML_TAG) == 0){
		s.addTag(OFXREMOTEUI_XML_TAG);
	}

	s.pushTag(OFXREMOTEUI_XML_TAG);

	XmlCounter counters;
	//for( auto ii = params.begin(); ii != params.end(); ++ii ){
	for(int i = 0; i < orderedKeys.size(); i++){

		string key = orderedKeys[i];
		RemoteUIParam &t = params[key];
		saveParamToXmlSettings(t, key, s, counters);
	}

	s.popTag(); //pop OFXREMOTEUI_XML_TAG

	if(!portIsSet){
		s.setValue(OFXREMOTEUI_XML_PORT_TAG, port, 0);
	}
	s.saveFile(fileName);
	dataMutex.unlock();
}

vector<string> ofxRemoteUIServer::loadFromXMLv1(const string &fileName){

	RLOG_WARNING << "Loading XML " << fileName << " with older format. Be aware that it will be saved with the new format!";
	vector<string> loadedParams;
	ofxXmlSettings s;
	bool exists = s.loadFile(fileName);
	unordered_map<string, bool> readKeys; //to keep track of duplicated keys;

	std::lock_guard<std::recursive_mutex> lock(dataMutex);
	if (exists){
		if( s.getNumTags(OFXREMOTEUI_XML_TAG) > 0 ){
			s.pushTag(OFXREMOTEUI_XML_TAG, 0);

			int numFloats = s.getNumTags(OFXREMOTEUI_FLOAT_PARAM_XML_TAG);
			for (int i=0; i< numFloats; i++){
				string paramName = s.getAttribute(OFXREMOTEUI_FLOAT_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, OFXREMOTEUI_UNKNOWN_PARAM_NAME_XML_KEY, i);
				if (readKeys.find(paramName) == readKeys.end()){
					readKeys[paramName] = true;
					float val = s.getValue(OFXREMOTEUI_FLOAT_PARAM_XML_TAG, 0.0, i);
					auto it = params.find(paramName);
					if ( it != params.end() ){  // found!
						loadedParams.emplace_back(paramName);
						auto & p = it->second;
						if(p.floatValAddr || (p.type == REMOTEUI_PARAM_FLOAT && p.writeValueBinding)){
							if(p.writeValueBinding){
								p.floatVal = ofClamp(val, p.minFloat, p.maxFloat);
								p.applyValueBinding();
							}else{
								*p.floatValAddr = val;
								p.floatVal = val;
								*p.floatValAddr = ofClamp(*p.floatValAddr, p.minFloat, p.maxFloat);
							}
							if(!paramsWereLoadedFromXML[paramName]){
								paramsFromXML[paramName] = params[paramName];
								paramsWereLoadedFromXML[paramName] = true;
							}
							if(verbose_) RLOG_VERBOSE << "Loading a FLOAT '" << paramName <<"' (" << ofToString(p.floatValAddr ? *p.floatValAddr : p.floatVal, 3) << ") from XML" ;
						}else{
							RLOG_ERROR << "ERROR at loading FLOAT (" << paramName << ")" ;
						}
					}else{
						RLOG_ERROR << "Float param '" << paramName << "' defined in xml not found in DB!" ;
					}
				}else{
					RLOG_ERROR << "Float param '" << paramName << "' defined twice in xml! Using first definition only" ;
				}
			}

			int numInts = s.getNumTags(OFXREMOTEUI_INT_PARAM_XML_TAG);
			for (int i=0; i< numInts; i++){
				string paramName = s.getAttribute(OFXREMOTEUI_INT_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, OFXREMOTEUI_UNKNOWN_PARAM_NAME_XML_KEY, i);
				if (readKeys.find(paramName) == readKeys.end()){
					readKeys[paramName] = true;
					int val = s.getValue(OFXREMOTEUI_INT_PARAM_XML_TAG, 0, i);
					auto it = params.find(paramName);
					if ( it != params.end() ){  // found!
						loadedParams.emplace_back(paramName);
						auto & p = it->second;
						if(p.intValAddr || (p.type == REMOTEUI_PARAM_INT && p.writeValueBinding)){
							if(p.writeValueBinding){
								p.intVal = ofClamp(val, p.minInt, p.maxInt);
								p.applyValueBinding();
							}else{
								*p.intValAddr = val;
								p.intVal = val;
								*p.intValAddr = ofClamp(*p.intValAddr, p.minInt, p.maxInt);
							}
							if(!paramsWereLoadedFromXML[paramName]){
								paramsFromXML[paramName] = params[paramName];
								paramsWereLoadedFromXML[paramName] = true;
							}
							if(verbose_) RLOG_VERBOSE << "loading an INT '" << paramName <<"' (" << (p.intValAddr ? *p.intValAddr : p.intVal) << ") from XML" ;
						}else{
							RLOG_ERROR << "ERROR at loading INT (" << paramName << ")" ;
						}
					}else{
						RLOG_ERROR << "Int param '" <<paramName << "' defined in xml not found in DB!" ;
					}
				}else{
					RLOG_ERROR << "Int param '" << paramName << "' defined twice in xml! Using first definition only" ;
				}
			}

			int numColors = s.getNumTags(OFXREMOTEUI_COLOR_PARAM_XML_TAG);
			for (int i=0; i< numColors; i++){
				string paramName = s.getAttribute(OFXREMOTEUI_COLOR_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, "OFXREMOTEUI_UNKNOWN_PARAM_NAME_XML_KEY", i);
				if (readKeys.find(paramName) == readKeys.end()){
					readKeys[paramName] = true;
					s.pushTag(OFXREMOTEUI_COLOR_PARAM_XML_TAG, i);
					int r = s.getValue("R", 0);
					int g = s.getValue("G", 0);
					int b = s.getValue("B", 0);
					int a = s.getValue("A", 0);
					auto it = params.find(paramName);
					if ( it != params.end() ){  // found!
						loadedParams.emplace_back(paramName);
						if(params[paramName].redValAddr != NULL){
							*params[paramName].redValAddr = r;
							params[paramName].redVal = r;
							*(params[paramName].redValAddr+1) = g;
							params[paramName].greenVal = g;
							*(params[paramName].redValAddr+2) = b;
							params[paramName].blueVal = b;
							*(params[paramName].redValAddr+3) = a;
							params[paramName].alphaVal = a;
							if(!paramsWereLoadedFromXML[paramName]){
								paramsFromXML[paramName] = params[paramName];
								paramsWereLoadedFromXML[paramName] = true;
							}
							if(verbose_) RLOG_VERBOSE << "Loading a COLOR '" << paramName <<"' (" << (int)*params[paramName].redValAddr << " " << (int)*(params[paramName].redValAddr+1) << " " << (int)*(params[paramName].redValAddr+2) << " " << (int)*(params[paramName].redValAddr+3)  << ") from XML" ;
						}else{
							RLOG_ERROR << "ERROR at loading COLOR (" << paramName << ")" ;
						}
					}else{
						RLOG_WARNING << "Color param '" <<paramName << "' defined in xml not found in DB!" ;
					}
					s.popTag();
				}else{
					RLOG_ERROR << "Color param '" << paramName << "' defined twice in xml! Using first definition only" ;
				}
			}

			int numEnums = s.getNumTags(OFXREMOTEUI_ENUM_PARAM_XML_TAG);
			for (int i=0; i< numEnums; i++){
				string paramName = s.getAttribute(OFXREMOTEUI_ENUM_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, OFXREMOTEUI_UNKNOWN_PARAM_NAME_XML_KEY, i);
				if (readKeys.find(paramName) == readKeys.end()){
					readKeys[paramName] = true;
					float val = s.getValue(OFXREMOTEUI_ENUM_PARAM_XML_TAG, 0, i);
					auto it = params.find(paramName);
					if ( it != params.end() ){  // found!
						loadedParams.emplace_back(paramName);
						if(params[paramName].intValAddr != NULL){
							*params[paramName].intValAddr = val;
							params[paramName].intVal = val;
							*params[paramName].intValAddr = ofClamp(*params[paramName].intValAddr, params[paramName].minInt, params[paramName].maxInt);
							if(!paramsWereLoadedFromXML[paramName]){
								paramsFromXML[paramName] = params[paramName];
								paramsWereLoadedFromXML[paramName] = true;
							}
							if(verbose_) RLOG_VERBOSE << "loading an ENUM '" << paramName <<"' (" << (int) *params[paramName].intValAddr << ") from XML" ;
						}else{
							RLOG_ERROR << "ERROR at loading ENUM (" << paramName << ")" ;
						}
					}else{
						RLOG_WARNING << "Enum param '" << paramName << "' defined in xml not found in DB!" ;
					}
				}else{
					RLOG_ERROR << "Enum param '" << paramName << "' defined twice in xml! Using first definition only" ;
				}
			}


			int numBools = s.getNumTags(OFXREMOTEUI_BOOL_PARAM_XML_TAG);
			for (int i=0; i< numBools; i++){
				string paramName = s.getAttribute(OFXREMOTEUI_BOOL_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, OFXREMOTEUI_UNKNOWN_PARAM_NAME_XML_KEY, i);
				if (readKeys.find(paramName) == readKeys.end()){
					readKeys[paramName] = true;
					float val = s.getValue(OFXREMOTEUI_BOOL_PARAM_XML_TAG, false, i);
					auto it = params.find(paramName);
					if ( it != params.end() ){  // found!
						loadedParams.emplace_back(paramName);
						auto & p = it->second;
						if(p.boolValAddr || (p.type == REMOTEUI_PARAM_BOOL && p.writeValueBinding)){
							if(p.writeValueBinding){
								p.boolVal = val != 0;
								p.applyValueBinding();
							}else{
								*p.boolValAddr = val;
								p.boolVal = val;
							}
							if(!paramsWereLoadedFromXML[paramName]){
								paramsFromXML[paramName] = params[paramName];
								paramsWereLoadedFromXML[paramName] = true;
							}
							if(verbose_) RLOG_VERBOSE << "loading a BOOL '" << paramName <<"' (" << p.boolVal << ") from XML" ;
						}else{
							RLOG_ERROR << "ERROR at loading BOOL (" << paramName << ")" ;
						}
					}else{
						RLOG_WARNING << "Bool param '" << paramName << "' defined in xml not found in DB!" ;
					}
				}else{
					RLOG_ERROR << "Bool param '" << paramName << "' defined twice in xml! Using first definition only" ;
				}
			}

			int numStrings = s.getNumTags(OFXREMOTEUI_STRING_PARAM_XML_TAG);
			for (int i=0; i< numStrings; i++){
				string paramName = s.getAttribute(OFXREMOTEUI_STRING_PARAM_XML_TAG, OFXREMOTEUI_PARAM_NAME_XML_KEY, OFXREMOTEUI_UNKNOWN_PARAM_NAME_XML_KEY, i);
				if (readKeys.find(paramName) == readKeys.end()){
					readKeys[paramName] = true;
					string val = s.getValue(OFXREMOTEUI_STRING_PARAM_XML_TAG, "", i);
					auto it = params.find(paramName);
					if ( it != params.end() ){  // found!
						loadedParams.emplace_back(paramName);
						if(params[paramName].stringValAddr != NULL){
							params[paramName].stringVal = val;
							*params[paramName].stringValAddr = val;
							if(!paramsWereLoadedFromXML[paramName]){
								paramsFromXML[paramName] = params[paramName];
								paramsWereLoadedFromXML[paramName] = true;
							}
							if(verbose_) RLOG_VERBOSE << "loading a STRING '" << paramName <<"' (" << (string) *params[paramName].stringValAddr << ") from XML" ;
						}
						else RLOG_ERROR << "ERROR at loading STRING (" << paramName << ")" ;
					}else{
						RLOG_WARNING << "String param '" << paramName << "' defined in xml not found in DB!" ;
					}
				}else{
					RLOG_ERROR << "String param '" << paramName << "' defined twice in xml! Using first definition only" ;
				}
			}
		}
	}

	vector<string> paramsNotInXML;
	for( auto ii = params.begin(); ii != params.end(); ++ii ){

		string paramName = (*ii).first;

		//param name found in xml
		if( find(loadedParams.begin(), loadedParams.end(), paramName) != loadedParams.end() ){

		}else{ //param name not in xml
			if ((*ii).second.type != REMOTEUI_PARAM_SPACER){ //spacers dont count as params really
				paramsNotInXML.emplace_back(paramName);
			}
		}
	}
	loadedFromXML = true;
	return paramsNotInXML;
}

string ofxRemoteUIServer::cleanCharsForFileSystem(const string & s){

	string r = s;
	//remove some chars that will confuse the fileSystem
	std::replace( r.begin(), r.end(), ':', '_');
	std::replace( r.begin(), r.end(), '/', '_');
	std::replace( r.begin(), r.end(), '\\', '_');
	std::replace( r.begin(), r.end(), '<', '_');
	std::replace( r.begin(), r.end(), '>', '_');
	std::replace( r.begin(), r.end(), '|', '_');
	return r;
}

void ofxRemoteUIServer::saveGroupToXMLv1(const string &filePath, const string &groupName){

	RLOG_NOTICE << "saving group to xml '" << filePath << "'" ;
	ofxXmlSettings s;
	s.loadFile(filePath);
	s.clear();
	s.addTag(OFXREMOTEUI_XML_TAG);
	s.pushTag(OFXREMOTEUI_XML_TAG);
	XmlCounter counters;

	for( auto ii = params.begin(); ii != params.end(); ++ii ){
		string key = (*ii).first;
		RemoteUIParam t = params[key];
		if( t.group != OFXREMOTEUI_DEFAULT_PARAM_GROUP && t.group == groupName ){
			saveParamToXmlSettings(t, key, s, counters);
		}
	}
	s.saveFile(filePath);
}


void ofxRemoteUIServer::addVariableWatch(const string & varName, float* varPtr, ofColor c){
	RemoteUIServerValueWatch w;
	w.type = REMOTEUI_PARAM_FLOAT;
	w.floatAddress = varPtr;
	if(c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0){
		c = ofColor::magenta;
	}
	w.color = c;
	varWatches[varName] = w;
	RLOG_NOTICE << "addVariableWatch() - added a watch for var named \"" << varName << "\"";
}


void ofxRemoteUIServer::addParamToPresetLoadIgnoreList(const std::string & param){
	paramsToIgnoreWhenLoadingPresets.emplace_back(param);
}

bool ofxRemoteUIServer::paramIsInPresetLoadIgnoreList(const std::string & param){
	auto it = std::find(paramsToIgnoreWhenLoadingPresets.begin(), paramsToIgnoreWhenLoadingPresets.end(), param);
	return it != paramsToIgnoreWhenLoadingPresets.end();
}


void ofxRemoteUIServer::removeParamFromPresetLoadIgnoreList(const std::string & param){
	auto it = std::find(paramsToIgnoreWhenLoadingPresets.begin(), paramsToIgnoreWhenLoadingPresets.end(), param);
	if(it != paramsToIgnoreWhenLoadingPresets.end()){
		paramsToIgnoreWhenLoadingPresets.erase(it);
	}
}

void ofxRemoteUIServer::clearParamToPresetLoadIgnoreList(){
	paramsToIgnoreWhenLoadingPresets.clear();
}


void ofxRemoteUIServer::addVariableWatch(const string & varName, int* varPtr, ofColor c){
	RemoteUIServerValueWatch w;
	w.type = REMOTEUI_PARAM_INT;
	w.intAddress = varPtr;
	if(c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0){
		c = ofColor::magenta;
	}
	w.color = c;
	varWatches[varName] = w;
	RLOG_NOTICE << "addVariableWatch() - added a watch for var named \"" << varName << "\"";
}


void ofxRemoteUIServer::addVariableWatch(const string & varName, bool* varPtr, ofColor c){
	RemoteUIServerValueWatch w;
	w.type = REMOTEUI_PARAM_BOOL;
	w.boolAddress = varPtr;
	if(c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0){
		c = ofColor::magenta;
	}
	w.color = c;
	varWatches[varName] = w;
	RLOG_NOTICE << "addVariableWatch() - added a watch for var named \"" << varName << "\"";
}

/*
void ofxRemoteUIServer::removeVariableWatch(const string &varName){

	auto find = varWatches.find(varName);
	if(find == varWatches.end()){
		RLOG_ERROR << "Can't removeVariableWatch() - var not found! : " << varName;
	}else{
		RLOG_NOTICE << "removeVariableWatch() - removed var '" << varName << "' from the watch list!";
		varWatches.erase(varName);
	}
}
*/


void ofxRemoteUIServer::onShowParamUpdateNotification(ScreenNotifArg& a){
	onScreenNotifications.addParamUpdate(a.paramName, a.p,
										 ofColor(a.p.r, a.p.g, a.p.b, a.p.a),
										 a.p.type == REMOTEUI_PARAM_COLOR ?
										 ofColor(a.p.redVal, a.p.greenVal, a.p.blueVal, a.p.alphaVal) :
										 ofColor(0,0,0,0)
										 );
}


void ofxRemoteUIServer::sendMessage(const ofxOscMessage & m) {
	#ifndef NO_RUI_WEB_INTERFACE
    {
        std::lock_guard<std::mutex> lock(wsState.connectionMutex);
        if (wsState.connected && wsState.ws) {
            try {
                const string json = oscToJson(m);
                wsState.ws->sendFrame(json.data(), static_cast<int>(json.size()), Poco::Net::WebSocket::FRAME_TEXT);
            } catch (const std::exception &e) {
                ofLogWarning("ofxRemoteUIServer") << "WebSocket send failed: " << e.what();
                try { wsState.ws->shutdown(); } catch (...) {}
            }
            return;
        }
    }
	#endif
	if(readyToSend && oscSender.getHost().size()){
		oscSender.sendMessage(m);
	}
}


#ifndef NO_RUI_WEB_INTERFACE

void ofxRemoteUIServer::startWebServer(int _port) {
	webPort = _port;
	webServer.setup(_port);
	webServer.start();
	RLOG_NOTICE << "setting up ofxRemoteUI Server HTTP GUI at port " << _port;
}


class MyWebSocketHandler: public Poco::Net::HTTPRequestHandler {
public:

	MyWebSocketHandler(ofxRemoteUIServer::WebSocketState * s){
		state = s;
	}

	ofxOscMessage jsonToOsc(ofJson & json){

		ofxOscMessage m;
		m.setAddress(json.count("addr") > 0 ? json["addr"].get<std::string>() : "NONE");
		ofJson & argv = json["args"];
		int argc = argv.size();

		for (int i = 0; i < argc; i++) {
			ofJson & arg = argv[i];
			switch (arg.type()) {

				case ofJson::value_t::number_integer:
				case ofJson::value_t::number_unsigned:
					m.addIntArg(arg);
					break;

				case ofJson::value_t::number_float:
					m.addFloatArg(arg);
					break;

				case ofJson::value_t::string:
					m.addStringArg(arg.get<std::string>());
					break;

				case ofJson::value_t::boolean:
					m.addBoolArg(arg.get<bool>());
					break;

				default:
					RLOG_NOTICE << "Possibly malformed JSON message";
					break;
			}
		}
		return m;
	}


	virtual void handleRequest(Poco::Net::HTTPServerRequest& request, Poco::Net::HTTPServerResponse& response){

		Poco::Net::WebSocket ws(request, response);
		ofLogNotice("MyWebSocketHandler") << "WebSocket handleRequest from " << request.clientAddress().toString();

        {
            std::lock_guard<std::mutex> lock(state->connectionMutex);
            if (state->connected) {
                ofLogWarning("MyWebSocketHandler") << "Another web client is already connected";
                ws.shutdown();
                return;
            }
            state->ws = &ws;
            state->connected = true;
        }

        try {
            std::string message;
            const size_t maxMessageSize = 1024 * 1024;
            ws.setMaxPayloadSize(static_cast<int>(maxMessageSize));
            bool receivingText = false;
            for (;;) {
                Poco::Buffer<char> buffer(0);
                int flags = 0;
                int n = ws.receiveFrame(buffer, flags);
                if (n < 0 || (n == 0 && flags == 0)) break;
                int opcode = flags & Poco::Net::WebSocket::FRAME_OP_BITMASK;
                if (opcode == Poco::Net::WebSocket::FRAME_OP_CLOSE) break;
                if (opcode == Poco::Net::WebSocket::FRAME_OP_PING) {
                    std::lock_guard<std::mutex> lock(state->connectionMutex);
                    ws.sendFrame(buffer.begin(), n, Poco::Net::WebSocket::FRAME_FLAG_FIN | Poco::Net::WebSocket::FRAME_OP_PONG);
                    continue;
                }
                if (opcode == Poco::Net::WebSocket::FRAME_OP_PONG) continue;
                if (opcode == Poco::Net::WebSocket::FRAME_OP_TEXT) {
                    message.clear();
                    receivingText = true;
                } else if (opcode != Poco::Net::WebSocket::FRAME_OP_CONT || !receivingText) {
                    throw std::runtime_error("Unexpected WebSocket frame");
                }
                if (message.size() + static_cast<size_t>(n) > maxMessageSize)
                    throw std::runtime_error("WebSocket message exceeds size limit");
                if (n > 0) message.append(buffer.begin(), static_cast<size_t>(n));
                if (!(flags & Poco::Net::WebSocket::FRAME_FLAG_FIN)) continue;
                receivingText = false;
                try {
                    ofJson json = ofJson::parse(message);
                    ofxOscMessage m = jsonToOsc(json);
                    m.setRemoteEndpoint(request.clientAddress().host().toString(), state->wsPort);
                    std::lock_guard<std::mutex> lock(state->wsMutex);
                    state->messages.emplace_back(m);
                } catch (const std::exception &e) {
                    ofLogWarning("MyWebSocketHandler") << "Invalid WebSocket message: " << e.what();
                }
            }
        } catch (const std::exception &e) {
            ofLogWarning("MyWebSocketHandler") << "WebSocket connection ended: " << e.what();
        }
        {
            std::lock_guard<std::mutex> lock(state->connectionMutex);
            state->connected = false;
            state->ws = nullptr;
        }
        ofLogNotice("MyWebSocketHandler") << "WS Client closing connection";
	}

protected:
	ofxRemoteUIServer::WebSocketState * state = nullptr;
};


class MyHTTPRequestHandlerFactory: public Poco::Net::HTTPRequestHandlerFactory {
public:
	MyHTTPRequestHandlerFactory(ofxRemoteUIServer::WebSocketState * s){
		state = s;
	};

	Poco::Net::HTTPRequestHandler* createRequestHandler(const Poco::Net::HTTPServerRequest& request){
        if (request.find("Upgrade") != request.end() && Poco::icompare(request["Upgrade"], "websocket") == 0)
            return new MyWebSocketHandler(state);
		return nullptr;
	}
protected:
	ofxRemoteUIServer::WebSocketState * state = nullptr;
};


void ofxRemoteUIServer::setupWebSocket(int port) {

	Poco::Net::HTTPServerParams * pParams = new Poco::Net::HTTPServerParams();
	pParams->setMaxQueued(10);
	pParams->setMaxThreads(2);

	Poco::Net::ServerSocket srs(port);
	wsState.wsPort = port;
	RLOG_NOTICE << "setting up WebSocket Server at port " << port;
	wsHttpServer = new Poco::Net::HTTPServer(new MyHTTPRequestHandlerFactory(&wsState), srs, pParams);
	wsHttpServer->start();
}


string ofxRemoteUIServer::oscToJson(const ofxOscMessage & m) {
    ofJson json;
    json["addr"] = m.getAddress();
    json["args"] = ofJson::array();
    for (int i = 0; i < m.getNumArgs(); ++i) {
        switch (m.getArgType(i)) {
            case OFXOSC_TYPE_INT32: json["args"].push_back(m.getArgAsInt(i)); break;
            case OFXOSC_TYPE_INT64: json["args"].push_back(m.getArgAsInt64(i)); break;
            case OFXOSC_TYPE_FLOAT: json["args"].push_back(m.getArgAsFloat(i)); break;
            case OFXOSC_TYPE_DOUBLE: json["args"].push_back(m.getArgAsDouble(i)); break;
            case OFXOSC_TYPE_STRING: json["args"].push_back(m.getArgAsString(i)); break;
            case OFXOSC_TYPE_CHAR: json["args"].push_back(std::string(1, m.getArgAsChar(i))); break;
            case OFXOSC_TYPE_TRUE:
            case OFXOSC_TYPE_FALSE: json["args"].push_back(m.getArgAsBool(i)); break;
            case OFXOSC_TYPE_RGBA_COLOR: json["args"].push_back(m.getArgAsRgbaColor(i)); break;
            default: json["args"].push_back(nullptr); break;
        }
    }
    return json.dump();
}

#endif

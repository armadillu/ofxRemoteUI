//
//  ofxRemoteUI.cpp
//  emptyExample
//
//  Created by Oriol Ferrer Mesià on 09/01/13.
//
//

#include "ofxRemoteUIClient.h"
#include <iostream>
#include <ctime>

using namespace std;

ofxRemoteUIClient::ofxRemoteUIClient(){
	readyToSend = false;
	timeSinceLastReply = 0;
	avgTimeSinceLastReply = 0;
	waitingForReply = false;
	callBack = NULL;
	verbose_ = false;
	broadcastReceiver.setup(OFXREMOTEUI_BROADCAST_PORT);
	OSCsetup = false;
	disconnectStrikes = OFXREMOTEUI_DISCONNECTION_STRIKES;
}

void ofxRemoteUIClient::setCallback( void (*callb)(RemoteUIClientCallBackArg) ){
	callBack = callb;
}

bool ofxRemoteUIClient::setup(string address, int port_){
	helloPending = false;
	helloWarningTimer = 0.f;
	helloRetries = 0;
	syncInProgress = false;
	syncCompleted = false;
	syncRequestPending = false;
	legacySyncPending = false;

	params.clear();
	orderedKeys.clear();
	presetNames.clear();

	if (port_ < 1000 || port_ >= 65535){
		RLOG_ERROR << "port must be between 1000 and 65534";
		OSCsetup = false;
		return OSCsetup;
	}

	port = port_;
	avgTimeSinceLastReply = timeSinceLastReply = timeCounter = 0.0f;
	waitingForReply = false;
	host = address;
	RLOG_NOTICE << "listening at port " << port + 1 << " ... " ;
	clearOscReceiverMsgQueue();
	try{
		#if defined(OF_AVAILABLE) || defined(REMOTEUI_OF_OSC)
		ofxOscReceiverSettings receiverSettings;
		receiverSettings.port = port + 1;
		receiverSettings.reuse = false;
		if (!oscReceiver.setup(receiverSettings)) {
			RLOG_ERROR << "could not listen for OSC replies on port " << port + 1;
			OSCsetup = false;
			return false;
		}
		#else
		oscReceiver.setup(port + 1);
		#endif
	}catch(...){
		RLOG_ERROR << "exception setting up OSC RX";
		OSCsetup = false;
		return false;
	}

	if(verbose_) RLOG_NOTICE << "connecting to " << address;
	try{
		#if defined(OF_AVAILABLE) || defined(REMOTEUI_OF_OSC)
		OSCsetup = oscSender.setup(address, port);
		#else
		oscSender.setup(address, port);
		OSCsetup = true;
		#endif
	}catch(std::exception & e){
		RLOG_ERROR << "exception setting up oscSender" << e.what();
		OSCsetup = false;
	}
	return OSCsetup;
}


vector<Neighbor> ofxRemoteUIClient::getNeighbors(){
	return closebyServers.getNeighbors();
}


void ofxRemoteUIClient::disconnect(){
	serverSupportsSliderRelease = false;
	syncInProgress = false;
	syncCompleted = false;
	syncRequestPending = false;
	legacySyncPending = false;

	if (!OSCsetup) return;
	if (readyToSend){
		RLOG_NOTICE << (helloPending ? "Stopping connection attempt to " : "Disconnecting from ") << host << ":" << port << "; sending /CIAO";
		sendCIAO();
		readyToSend = false;
		helloPending = false;
		presetNames.clear();
		watchedParams.clear();
	}else{
		if(verbose_) RLOG_NOTICE << "can't disconnect(); we arent connected!" ;
	}
}


void ofxRemoteUIClient::connect(){
	OSC_CHECK;
	if(!readyToSend){
		serverSupportsSliderRelease = false;
		helloPending = true;
		helloWarningTimer = 0.f;
		helloRetries = 0;
		RLOG_NOTICE << "Connecting to " << host << ":" << port << "; sending /HELO";
		sendHELLO();	//on first connect, send HI!
		sendTEST();		//and a lag test
		readyToSend = true;
		disconnectStrikes = OFXREMOTEUI_DISCONNECTION_STRIKES;
	}else{
		if(verbose_) RLOG_NOTICE << "can't connect() now, we are already connected!" ;
	}
}


void ofxRemoteUIClient::saveCurrentStateToDefaultXML(){
	OSC_CHECK;
	sendSAVE();
}


void ofxRemoteUIClient::restoreAllParamsToInitialXML(){
	OSC_CHECK;
	sendRESX(); 
}


void ofxRemoteUIClient::restoreAllParamsToDefaultValues(){
	OSC_CHECK;
	sendRESD();
}


void ofxRemoteUIClient::updateAutoDiscovery(float dt){

	bool neigbhorChange = false;
	bool neighborJustLaunched = false;
	//listen for broadcast from all servers in the broadcast channel OFXREMOTEUI_BROADCAST_PORT
	while( broadcastReceiver.hasWaitingMessages() ){// check for waiting messages from client
		ofxOscMessage m;
		broadcastReceiver.getNextMessage(m);
		//only accept known RUI Address 
		if(m.getAddress() == "/ServerBroadcast" || m.getAddress() == "/ofxRemoteUI"){
			string host = m.getRemoteHost();
			neigbhorChange |= closebyServers.gotPing( host, m.getArgAsInt32(0)/*port*/, m.getArgAsString(1)/*computerName*/, m.getArgAsString(2)/*binaryName*/);
			//read the broadcast sequence number
			int broadcastSequenceNumber = m.getArgAsInt32(3);
			neighborJustLaunched = (broadcastSequenceNumber == 0); //keep track of just launched apps
			if(neighborJustLaunched){
				if(callBack != NULL){
					RemoteUIClientCallBackArg cbArg; // to notify our "delegate"
					cbArg.action = NEIGHBOR_JUST_LAUNCHED_SERVER;
					cbArg.host = host;
					cbArg.port = m.getArgAsInt32(0);
					callBack(cbArg);
				}
			}
		}
	}

	neigbhorChange |= closebyServers.update(dt);

	if(neigbhorChange){
		if(callBack != NULL){
			RemoteUIClientCallBackArg cbArg; // to notify our "delegate"
			cbArg.action = NEIGHBORS_UPDATED;
			callBack(cbArg);
		}
	}
}


void ofxRemoteUIClient::update(float dt){

	//cout << "ofxRemoteUIClient::update readyToSend = " << readyToSend ;


	if (readyToSend){ // if connected

		OSC_CHECK;
		if (helloPending) helloWarningTimer += dt;
		if (syncInProgress && !syncCompleted) syncNoProgressTimer += dt;

		if (syncRequestPending && (syncRequestTimer += dt) >= ofxRemoteUISyncSettings::requestRetryIntervalSeconds) {
			syncRequestTimer = 0.f;
			RLOG_WARNING << "Parameter sync /REQU unanswered; retrying";
			ofxOscMessage request;
			request.setAddress("/REQU");
			request.addStringArg("ACK1");
			sendMessage(request);
		}

		timeCounter += dt;
		timeSinceLastReply += dt;

		if (timeCounter > OFXREMOTEUI_LATENCY_TEST_RATE){

			if(waitingForReply){ //we never heard back from the client, keep count of how many we missed
				if(verbose_ && disconnectStrikes < 2) RLOG_NOTICE << "missed some /TEST packets... (" << disconnectStrikes << " left before we disconnect)" ;
				disconnectStrikes--;
			}else{
				disconnectStrikes = OFXREMOTEUI_DISCONNECTION_STRIKES; //reset the strike count, we heard back from server
			}

			if (helloPending && disconnectStrikes < 0) disconnectStrikes = 0;
			if(disconnectStrikes >= 0){ //we got a reply, time to send another test pkt

				timeCounter = 0.0f; //reset timer
				sendTEST();
			}else{ //we tried for too long, out of strikes! assume server is gone
				RLOG_WARNING << "Connection to " << host << ":" << port << " timed out"
					<< (helloPending ? " before receiving /HELO" : "");
				avgTimeSinceLastReply = -1;
				disconnect(); // testing here
				params.clear();
				orderedKeys.clear();
			}
		}

		while( oscReceiver.hasWaitingMessages() ){// check for waiting messages from server

			ofxOscMessage m;
			if (!oscReceiver.getNextMessage(m)) break;

			DecodedMessage dm = decode(m);
			RemoteUIClientCallBackArg cbArg; // to notify our "delegate"
			string host = m.getRemoteHost();
			cbArg.host = host;

			switch (dm.action) {

				case WATCH_LIST_ACTION: {
					std::set<std::string> received;
					bool valid = true;
					for (size_t i = 0; i < m.getNumArgs(); ++i) {
						if (m.getArgType(i) != OFXOSC_TYPE_STRING) { valid = false; break; }
						received.insert(m.getArgAsString(i));
					}
					if (valid) watchedParams.swap(received);
				} break;

				case SEND_LOG_LINE_ACTION:{
					cbArg.msg = m.getArgAsString(0); //only one arg for the log msg
					if(callBack != NULL){
						cbArg.action = SERVER_SENT_LOG_LINE;
						callBack(cbArg);
					}else{
						RLOG_NOTICE << cbArg.msg ;
					}
				}break;

				case HELO_ACTION:{ //server says hi back, we ask for a big update
					if (!helloPending) break; // Ignore delayed replies to earlier /HELO retries.
					helloPending = false;
					serverSupportsSliderRelease = false;
					// lets see if the server supports SLDR
					for (size_t i = 0; i < m.getNumArgs(); ++i) {
						if (m.getArgType(i) == OFXOSC_TYPE_STRING && m.getArgAsString(i) == "SLDR"){
							serverSupportsSliderRelease = true;
						}
					}
					disconnectStrikes = OFXREMOTEUI_DISCONNECTION_STRIKES;
					RLOG_NOTICE << "Received /HELO from " << host << ":" << port;
					requestCompleteUpdate();
					if(callBack != NULL){
						cbArg.action = SERVER_CONNECTED;
						callBack(cbArg);
					}
				}break;

				case REQUEST_ACTION: //server closed the REQU, so we should have all the params
					if (m.getNumArgs() >= 2 && m.getArgType(0) == OFXOSC_TYPE_STRING && m.getArgType(1) == OFXOSC_TYPE_INT32) {
						const string phase = m.getArgAsString(0);
						const int token = m.getArgAsInt32(1);
						if (phase == "ACK1_BEGIN") {
							syncRequestPending = false;
							if (!syncInProgress || syncToken != token) {
								RLOG_NOTICE << "Received /REQU ACK1_BEGIN from " << host << ":" << port << " (token " << token << ")";
								syncToken = token;
								syncCompleted = false;
								syncOrder.clear();
								syncTotalCount = ofxRemoteUISyncSettings::unknownParameterCount;
								syncRetryCount = 0;
								syncNoProgressTimer = 0.f;
							}
							syncInProgress = true;
							if (m.getNumArgs() >= 3 && m.getArgType(2) == OFXOSC_TYPE_INT32) syncTotalCount = m.getArgAsInt32(2);
							if (m.getNumArgs() >= 5 && m.getArgType(3) == OFXOSC_TYPE_INT32 && m.getArgType(4) == OFXOSC_TYPE_INT32) {
								const int retries = m.getArgAsInt32(3);
								if (retries > syncRetryCount) {
									syncRetryCount = retries;
									RLOG_WARNING << "Parameter sync retry " << retries << ": " << m.getArgAsInt32(4)
										<< " parameters still unacknowledged (data or acknowledgements may have been lost or delayed)";
								}
							}
							break;
						}
						if (phase == "ACK1_END") {
							if (!syncInProgress || syncToken != token) break;
							acknowledgeSyncParam(token, "");
							if (syncCompleted) break;
							syncCompleted = true;
							RLOG_NOTICE << "Received /REQU ACK1_END from " << host << ":" << port << ": " << syncOrder.size() << " parameters";
							{
								std::lock_guard<std::recursive_mutex> lock(dataMutex);
								std::vector<string> order;
								std::set<string> included;
								for (const auto &entry : syncOrder) if (params.count(entry.second) && included.insert(entry.second).second) order.push_back(entry.second);
								for (const auto &entry : orderedKeys) if (included.insert(entry.second).second) order.push_back(entry.second);
								orderedKeys.clear();
								for (size_t i = 0; i < order.size(); ++i) orderedKeys[static_cast<int>(i)] = order[i];
							}
						}
					}
					else if (syncInProgress && !syncCompleted) break;
					else {
						if (syncRequestPending) RLOG_NOTICE << "Received legacy /REQU response from " << host << ":" << port << ": " << orderedKeys.size() << " parameters received";
						syncRequestPending = false;
						legacySyncPending = false;
					}
					if(verbose_) RLOG_VERBOSE << host << " says /REQU!" ;
					if(callBack != NULL){
						cbArg.action = SERVER_SENT_FULL_PARAMS_UPDATE;
						callBack(cbArg);
					}
					break;

				case SEND_PARAM_ACTION:{ //server is sending us an updated val
					if(verbose_) RLOG_VERBOSE << host << " says SEND_PARAM_ACTION!" ;
					updateParamFromDecodedMessage(m, dm);
					const int n = m.getNumArgs();
					if (syncInProgress && !syncCompleted && n >= 2 && m.getArgType(n - 2) == OFXOSC_TYPE_INT32 &&
						m.getArgType(n - 1) == OFXOSC_TYPE_INT32 && m.getArgAsInt32(n - 2) == syncToken) {
						const int index = m.getArgAsInt32(n - 1);
						if (syncOrder.find(index) == syncOrder.end()) syncNoProgressTimer = 0.f;
						syncOrder[index] = dm.paramName;
						acknowledgeSyncParam(syncToken, dm.paramName);
					}
				}
					break;

				case CIAO_ACTION:{
					RLOG_NOTICE << "Received /CIAO from " << host << ":" << port;
					helloPending = false;
					if(callBack != NULL){
						cbArg.action = SERVER_DISCONNECTED;
						callBack(cbArg);
					}
					sendCIAO();
					params.clear();
					orderedKeys.clear();
					watchedParams.clear();
					clearOscReceiverMsgQueue();
					readyToSend = false;
				}break;

				case TEST_ACTION: // we got a reply from the server, lets measure how long it took;
					waitingForReply = false;
					if (avgTimeSinceLastReply > 0.0f){
						avgTimeSinceLastReply = 0.8 * (avgTimeSinceLastReply) + 0.2 * (timeSinceLastReply);
					}else{
						avgTimeSinceLastReply = timeSinceLastReply ;
					}
					timeSinceLastReply = 0.0f;
					break;

				case PRESET_LIST_ACTION: //server sends us the list of current presets
					if(verbose_) RLOG_VERBOSE << host << " says PRESET_LIST_ACTION!" ;
					fillPresetListFromMessage(m);
					if(callBack != NULL){
						cbArg.action = SERVER_PRESETS_LIST_UPDATED;
						callBack(cbArg);
					}
					break;

				case GET_MISSING_PARAMS_IN_PRESET:
					if(callBack != NULL){
						cbArg.action = SERVER_REPORTS_MISSING_PARAMS_IN_PRESET;
						for (int i = 0; i < (int)m.getNumArgs(); i++){
							cbArg.paramList.emplace_back(m.getArgAsString(i));
						}
						callBack(cbArg);
					}
					break;

				case SET_PRESET_ACTION: // server confirms that it has set the preset, request a full update
					if(verbose_) RLOG_VERBOSE << host << " says SET_PRESET_ACTION!" ;
					requestCompleteUpdate();
					if(callBack != NULL){
						cbArg.action = SERVER_DID_SET_PRESET;
						cbArg.msg = m.getArgAsString(0);
						callBack(cbArg);
					}
					break;

				case SAVE_PRESET_ACTION:{ // server confirms that it has save the preset,
					if(verbose_) RLOG_VERBOSE << host << " says SAVE_PRESET_ACTION!" ;
					vector<string> a;
					sendPREL(a); //request preset list to server, send empty vector
					cbArg.action = SERVER_SAVED_PRESET;
					cbArg.msg = m.getArgAsString(0);
					if(callBack != NULL) callBack(cbArg);
				}break;

				case DELETE_PRESET_ACTION:{ // server confirms that it has deleted preset
					if(verbose_) RLOG_VERBOSE << host << " says DELETE_PRESET_ACTION!" ;
					vector<string> a;
					sendPREL(a); //request preset list to server, send empty vector
					if(callBack != NULL){
						cbArg.action = SERVER_DELETED_PRESET;
						cbArg.msg = m.getArgAsString(0);
						callBack(cbArg);
					}
				}break;

				case RESET_TO_XML_ACTION:{ // server confrims
					if(verbose_) RLOG_VERBOSE << host << " says RESET_TO_XML_ACTION!" ;
					requestCompleteUpdate();
					if(callBack != NULL){
						cbArg.action = SERVER_DID_RESET_TO_XML;
						callBack(cbArg);
					}
				}break;

				case RESET_TO_DEFAULTS_ACTION:{ // server confrims
					if(verbose_) RLOG_VERBOSE  << host << " says RESET_TO_DEFAULTS_ACTION!" ;
					requestCompleteUpdate();
					if(callBack != NULL){
						cbArg.action = SERVER_DID_RESET_TO_DEFAULTS;
						callBack(cbArg);
					}
				}break;

				case SAVE_CURRENT_STATE_ACTION: // server confirms that it has saved
					if(verbose_) RLOG_VERBOSE << host << " says SAVE_CURRENT_STATE_ACTION!" ;
					if(callBack != NULL){
						cbArg.action = SERVER_CONFIRMED_SAVE;
						callBack(cbArg);
					}
					break;

				case SET_GROUP_PRESET_ACTION: // server confirms that it has set the group preset, request a full update
					if(verbose_) RLOG_VERBOSE << host << " says SET_GROUP_PRESET_ACTION!" ;
					requestCompleteUpdate();
					if(callBack != NULL){
						cbArg.action = SERVER_DID_SET_GROUP_PRESET;
						cbArg.msg = m.getArgAsString(0);
						cbArg.group = m.getArgAsString(1);
						callBack(cbArg);
					}
					break;

				case SAVE_GROUP_PRESET_ACTION:{ // server confirms that it has saved the group preset,
					if(verbose_) RLOG_VERBOSE << host << " says SAVE_GROUP_PRESET_ACTION!" ;
					vector<string> a;
					sendPREL(a); //request preset list to server, send empty vector
					cbArg.action = SERVER_SAVED_GROUP_PRESET;
					cbArg.msg = m.getArgAsString(0);
					cbArg.group = m.getArgAsString(1);
					if(callBack != NULL) callBack(cbArg);
				}break;

				case DELETE_GROUP_PRESET_ACTION:{ // server confirms that it has deleted the group preset
					if(verbose_) RLOG_VERBOSE << host << " says DELETE_GROUP_PRESET_ACTION!" ;
					vector<string> a;
					sendPREL(a); //request preset list to server, send empty vector
					if(callBack != NULL){
						cbArg.action = SERVER_DELETED_GROUP_PRESET;
						cbArg.msg = m.getArgAsString(0);
						cbArg.group = m.getArgAsString(1);
						callBack(cbArg);
					}
				}break;

				case REMOVE_PARAM:{
					if(verbose_) RLOG_NOTICE << "client confirms that it removed param named: " << dm.paramName;
					removeParamFromDB(dm.paramName);
					if(callBack != NULL){
						cbArg.action = SERVER_ASKED_TO_REMOVE_PARAM;
						cbArg.msg = dm.paramName;
						callBack(cbArg);
					}
				}break;

				default: RLOG_ERROR << "update >> UNKNOWN ACTION: '" << m.getAddress()
					<< "' from " << host << ":" << m.getRemotePort()
					<< " (" << m.getNumArgs() << " arguments)" << endl; break;
			}
		}
		// Process received messages before deciding whether the handshake has timed out.
		if (helloPending && helloWarningTimer >= ofxRemoteUIConnectionSettings::helloWarningIntervalSeconds) {
			helloWarningTimer = 0.f;
			if (helloRetries >= ofxRemoteUIConnectionSettings::helloMaxRetries) {
				RLOG_WARNING << "Connection to " << host << ":" << port << " timed out after "
					<< helloRetries << " /HELO retries";
				avgTimeSinceLastReply = -1;
				disconnect();
				params.clear();
				orderedKeys.clear();
				return;
			}
			++helloRetries;
			RLOG_WARNING << "Still waiting for /HELO response from " << host << ":" << port
				<< "; sending /HELO retry " << helloRetries << "/" << ofxRemoteUIConnectionSettings::helloMaxRetries;
			sendHELLO();
		}
		if (syncInProgress && !syncCompleted && syncNoProgressTimer >= ofxRemoteUISyncSettings::noProgressWarningIntervalSeconds) {
			if (syncTotalCount >= 0 && syncOrder.size() >= static_cast<std::size_t>(syncTotalCount)) {
				RLOG_WARNING << "Parameter sync: waiting for completion; no progress for " << ofxRemoteUISyncSettings::noProgressWarningIntervalSeconds << " seconds ("
					<< syncOrder.size() << "/" << syncTotalCount << " parameters received)";
			} else {
				RLOG_WARNING << "Parameter sync: no new parameters received for " << ofxRemoteUISyncSettings::noProgressWarningIntervalSeconds << " seconds ("
					<< syncOrder.size() << " received" << (syncTotalCount < 0 ? ", total unknown" : " of " + std::to_string(syncTotalCount)) << ")";
			}
			syncNoProgressTimer = 0.f;
		}
	}
}

void ofxRemoteUIClient::removeParamFromDB(const string & paramName){

	auto it = params.find(paramName);

	if (it != params.end()){

		if(verbose_) RLOG_WARNING << "removing Param '" << paramName << "' from DB!" ;

		params.erase(it);

		it = paramsFromCode.find(paramName);
		if (it != paramsFromCode.end()){
			paramsFromCode.erase(paramsFromCode.find(paramName));
		}

		it = paramsFromXML.find(paramName);
		if (it != paramsFromXML.end()){
			paramsFromXML.erase(it);
		}

		//re-create orderedKeys
		vector<string> myOrderedKeys;
		for(auto iterator = orderedKeys.begin(); iterator != orderedKeys.end(); iterator++) {
			if (iterator->second != paramName){
				myOrderedKeys.emplace_back(iterator->second);
			}
		}
		orderedKeys.clear();
		for (size_t i = 0; i < myOrderedKeys.size(); ++i) {
			orderedKeys[static_cast<int>(i)] = myOrderedKeys[i];
		}

	}else{
		RLOG_ERROR << "removeParamFromDB >> trying to delete an nonexistent param (" << paramName << ")" ;
	}
}


void ofxRemoteUIClient::setPreset(const string &preset){
	sendSETP(preset);
}

void ofxRemoteUIClient::savePresetWithName(const string &presetName){
	sendSAVP(presetName);
}

void ofxRemoteUIClient::deletePreset(const string &presetName){
	sendDELP(presetName);
}

void ofxRemoteUIClient::setGroupPreset(const string &preset, const string &group){
	sendSETp(preset, group);
}

void ofxRemoteUIClient::saveGroupPresetWithName(const string &presetName, const string &group){
	sendSAVp(presetName, group);
}

void ofxRemoteUIClient::deleteGroupPreset(const string &presetName, const string &group){
	sendDELp(presetName, group);
}


void ofxRemoteUIClient::fillPresetListFromMessage(const ofxOscMessage &m){

	int n = (int)m.getNumArgs();

	//check if server has no presets at all
	if (n == 1){
		if(m.getArgAsString(0) == OFXREMOTEUI_NO_PRESETS){ //if no prests, server sends only one with this value
			//we know there's no presets
		}
	}
	presetNames.clear();
	for(int i = 0; i < n; i++){
		presetNames.emplace_back( m.getArgAsString(i));
	}
	std::sort(presetNames.begin(), presetNames.end());
}


void ofxRemoteUIClient::trackParam(const string &paramName, float* param){
	RemoteUIParam p;
	auto it = params.find(paramName);
	if ( it == params.end() ){	//not found! we add it
		p.type = REMOTEUI_PARAM_FLOAT;
	}else{
		p = params[paramName];
		if (p.type != REMOTEUI_PARAM_FLOAT ){
			RLOG_ERROR << "wtf called trackParam(float) on a param that's not a float!" ;
		}
	}
	p.floatValAddr = param;
	addParamToDB(p, paramName);
}


void ofxRemoteUIClient::trackParam(const string &paramName, int* param){
	RemoteUIParam p;
	auto it = params.find(paramName);
	if ( it == params.end() ){	//not found! we add it
		p.type = REMOTEUI_PARAM_INT;
	}else{
		p = params[paramName];
		if (p.type != REMOTEUI_PARAM_INT ){
			RLOG_ERROR << "wtf called trackParam(int) on a param that's not a int!" ;
		}
	}
	p.intValAddr = param;
	addParamToDB(p, paramName);
}


void ofxRemoteUIClient::trackParam(const string &paramName, int* param, const vector<string> &list){ //FIXME: trackParam
	RemoteUIParam p;
	auto it = params.find(paramName);
	if ( it == params.end() ){	//not found! we add it
		p.type = REMOTEUI_PARAM_ENUM;
	}else{
		p = params[paramName];
		if (p.type != REMOTEUI_PARAM_ENUM ){
			RLOG_ERROR << "wtf called trackParam(int) on a param that's not a int!" ;
		}
	}
	p.intValAddr = param;
	addParamToDB(p, paramName);
}


void ofxRemoteUIClient::trackParam(const string &paramName, string* param){
	RemoteUIParam p;
	auto it = params.find(paramName);
	if ( it == params.end() ){	//not found! we add it
		p.type = REMOTEUI_PARAM_STRING;
	}else{
		p = params[paramName];
		if (p.type != REMOTEUI_PARAM_STRING ){
			RLOG_ERROR << "wtf called trackParam(string) on a param that's not a string!" ;
		}
	}
	p.stringValAddr = param;
	addParamToDB(p, paramName);
}


void ofxRemoteUIClient::trackParam(const string &paramName, bool* param){
	RemoteUIParam p;
	auto it = params.find(paramName);
	if ( it == params.end() ){	//not found! we add it
		p.type = REMOTEUI_PARAM_BOOL;
	}else{
		p = params[paramName];
		if (p.type != REMOTEUI_PARAM_BOOL ){
			RLOG_ERROR << "wtf called trackParam(bool) on a param that's not a bool!" ;
		}
	}
	p.boolValAddr = param;
	addParamToDB(p, paramName);
}


void ofxRemoteUIClient::trackParam(const string &paramName, unsigned char* param){
	RemoteUIParam p;
	auto it = params.find(paramName);
	if ( it == params.end() ){	//not found! we add it
		p.type = REMOTEUI_PARAM_COLOR;
	}else{
		p = params[paramName];
		if (p.type != REMOTEUI_PARAM_COLOR ){
			RLOG_ERROR << "wtf called trackParam(color) on a param that's not a color!" ;
		}
	}
	p.redValAddr = param;
	addParamToDB(p, paramName);
}


void ofxRemoteUIClient::sendUntrackedParamUpdate(const RemoteUIParam &p, const string &paramName){
	RemoteUIParam updated = p;
	dataMutex.lock();
	auto existing = params.find(paramName);
	if (existing == params.end() || !p.isEqualTo(existing->second)) updated.lastModifiedUnix = std::time(nullptr);
	else updated.lastModifiedUnix = existing->second.lastModifiedUnix;
	params[paramName] = updated; //FIXME: error check!
	dataMutex.unlock();
	vector<string>list;
	list.emplace_back(paramName);
	sendUpdateForParamsInList(list);
}

void ofxRemoteUIClient::markParamModifiedNow(const string &paramName){
	dataMutex.lock();
	auto it = params.find(paramName);
	if (it != params.end()) it->second.lastModifiedUnix = std::time(nullptr);
	dataMutex.unlock();
}

void ofxRemoteUIClient::sendTrackedParamUpdate(const string &paramName){

	auto it = params.find(paramName);
	if ( it != params.end() ){
		syncParamToPointer(paramName);
		sendParam(paramName, params[paramName]);
	}else{
		RLOG_ERROR << "sendTrackedParamUpdate >> param '" + paramName + "' not found!" ;
	}
}

void ofxRemoteUIClient::sendSliderReleased(const std::string &paramName){
	if (!readyToSend || !serverSupportsSliderRelease || paramName.empty()) return;
	ofxOscMessage m;
	m.setAddress("/SLDR");
	m.addStringArg(paramName);
	sendMessage(m);
}

void ofxRemoteUIClient::sendMessage(const ofxOscMessage & m){
    oscSender.sendMessage((ofxOscMessage &)m);
}

void ofxRemoteUIClient::setParamWatched(const std::string &name, bool watched){
	if (!readyToSend) return;
	ofxOscMessage m;
	m.setAddress("/WATC");
	m.addStringArg(name);
	m.addIntArg(watched ? 1 : 0);
	sendMessage(m);
}

void ofxRemoteUIClient::removeAllParamWatches(){
	if (!readyToSend) return;
	ofxOscMessage m;
	m.setAddress("/WCLR");
	sendMessage(m);
}

bool ofxRemoteUIClient::isParamWatched(const std::string &name) const{
	return watchedParams.count(name) != 0;
}

void ofxRemoteUIClient::requestCompleteUpdate(){
	//cout << "ofxRemoteUIClient: requestCompleteUpdate()" ;
	if(readyToSend){
		RLOG_NOTICE << "Sending /REQU ACK1 to " << host << ":" << port;
		syncInProgress = false;
		syncCompleted = false;
		syncRequestPending = true;
		legacySyncPending = false;
		syncRequestTimer = 0.f;
		syncNoProgressTimer = 0.f;
		syncOrder.clear();
		syncTotalCount = ofxRemoteUISyncSettings::unknownParameterCount;
		syncRetryCount = 0;
		ofxOscMessage request;
		request.setAddress("/REQU");
		request.addStringArg("ACK1");
		sendMessage(request);
		vector<string> a;
		sendPREL(a);
	}
}


void ofxRemoteUIClient::requestUnacknowledgedUpdate(){
	if (!readyToSend) return;
	syncInProgress = false;
	syncCompleted = false;
	syncRequestPending = false;
	legacySyncPending = true;
	syncTotalCount = ofxRemoteUISyncSettings::unknownParameterCount;
	sendREQU();
	vector<string> presets;
	sendPREL(presets);
}

void ofxRemoteUIClient::acknowledgeSyncParam(int token, const string &name){
	ofxOscMessage ack;
	ack.setAddress("/ACKP");
	ack.addIntArg(token);
	ack.addStringArg(name);
	sendMessage(ack);
}

bool ofxRemoteUIClient::isReadyToSend(){
	return readyToSend;
}

bool ofxRemoteUIClient::isSetup(){
	return OSCsetup;
}





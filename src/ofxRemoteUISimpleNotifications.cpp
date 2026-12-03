//
//  ofxRemoteUISimpleNotifications.cpp
//  emptyExample
//
//  Created by Oriol Ferrer Mesià on 18/11/13.
//
//

#include "ofxRemoteUISimpleNotifications.h"

#ifdef USE_OFX_FONTSTASH2
#include "ofxFontStash2.h"
#endif

#ifdef USE_OFX_FONTSTASH
#include "ofxFontStash.h"
#endif

#include "ofExistsTest.h"

void ofxRemoteUISimpleNotifications::update(float dt){

	vector<int> toDeleteIndexes;
	//walk all notif, write down expired ones's indexes
	for(size_t i = 0; i < notifications.size(); i++){
		notifications[i].time -= dt;
		if( notifications[i].time < 0.0f ){
			toDeleteIndexes.emplace_back(i);
		}
	}
	//delete expired notifications
	for(int i = toDeleteIndexes.size() - 1; i >= 0; i--){
		notifications.erase( notifications.begin() + toDeleteIndexes[i] );
	}

	vector<string> toDeleteParams;
	typedef std::map<string, ParamNotification>::iterator it_type;
	for(it_type it = paramNotifications.begin(); it != paramNotifications.end(); it++) {
		//it->first;
		it->second.time -= dt;
		if( it->second.time < 0.0f ){
			toDeleteParams.emplace_back(it->first);
		}
	}

	//delete expired paramUpdates
	for(size_t i = 0; i < toDeleteParams.size(); i++){
		paramNotifications.erase( toDeleteParams[i] );
	}

	//delete expired log lines
	toDeleteIndexes.clear();
	for(size_t i = 0; i < logLines.size(); i++){
		logLines[i].time -= dt;
		if (logLines[i].highlight > 0.0f) logLines[i].highlight -= dt * 0.75;
		if( logLines[i].time < 0.0f ){
			toDeleteIndexes.emplace_back(i);
		}
	}

	//delete expired logLines
	for(int i = toDeleteIndexes.size() - 1; i >= 0; i--){
		logLines.erase( logLines.begin() + toDeleteIndexes[i] );
	}
};

void ofxRemoteUISimpleNotifications::draw(float x, float y){

	float yy = y;

	for(size_t i = 0; i < notifications.size(); i++){
		float a = ofClamp( RUI_NOTIFICATION_ALPHA_OVERFLOW * notifications[i].time, 0.0f, 1.0f);
		auto box = drawStringWithBox("ofxRemoteUIServer: " + notifications[i].msg,
									 x,
									 yy,
									 ofColor(0, 255 * a),
									 RUI_NOTIFICATION_COLOR
									 );
		yy -= box.height;
	}

	for(size_t i = 0; i < logLines.size(); i++){
		float a = ofClamp( RUI_NOTIFICATION_ALPHA_OVERFLOW * logLines[i].time, 0.0f, 1.0f);
		string repeatCount;
		if (logLines[i].repeatCount > 1) repeatCount = " (x" + ofToString(logLines[i].repeatCount) + ")";
		float highlight = ofClamp(logLines[i].highlight, 0, 1); //will decrease from 1 to 0 over time
		float blink = highlight > 0.0f ? highlight * (2.0f - highlight) * fabs(sin(3 * M_PI * highlight)) : 0.0f;
		ofColor fontColor = RUI_LOG_COLOR; fontColor.a = 255;
		ofColor rainbow;
		if(blink > 0.01){
			rainbow.setHsb((30 * ofGetFrameNum())%255, 255, 255);
		}
		auto box = drawStringWithBox("Log: " + logLines[i].logLine + repeatCount,
									 x + 20 * blink,
									 yy,
									 ofColor(0, 255 * a),
									 rainbow * blink + fontColor * (1.0 - blink)
									 );
		yy -= box.height;
	}

	typedef std::map<string, ParamNotification>::iterator it_type;
	for(it_type it = paramNotifications.begin(); it != paramNotifications.end(); it++){

		float a = ofClamp( RUI_NOTIFICATION_ALPHA_OVERFLOW * it->second.time, 0.0f, 1.0f);
		float fresh = 1.0f - ofClamp((screenTime + 1) - it->second.time, 0.0f, 1.0f);

		string total = it->first + ": " + it->second.value;
		ofColor bgColor = (fresh > 0.1 ) ? it->second.bgColor : ofColor(it->second.bgColor, 255 * a);
		auto box = drawStringWithBox( total,
									 x,
									 yy,
									 bgColor,
									 ofColor::black
									 );

		int xx = x + total.length() * 8 + 4;
		int yyy = yy + 6 - RUI_NOTIFICATION_LINEHEIGHT;
		#ifdef USE_OFX_SLUG
		if(fontRenderer == RENDER_WITH_OFXSLUG){
			xx = std::ceil(box.getRight());
			yyy = box.getBottom() - RUI_NOTIFICATION_LINEHEIGHT;
		}
		#endif
		#ifdef USE_OFX_FONTSTASH
		if(fontRenderer == RENDER_WITH_OFXFONTSTASH && (it->second.color.a != 0 || it->second.range)) flushText();
		#endif
		if (it->second.color.a != 0){ //this is a color type param - draw swatch
			ofPushStyle();
			ofSetColor(it->second.color, a * 255);

			switch (fontRenderer) {

				case RENDER_WITH_OF_BITMAP_FONT:
					ofDrawRectangle(xx, yyy , 40, RUI_NOTIFICATION_LINEHEIGHT); break;

#ifdef USE_OFX_FONTSTASH
				case RENDER_WITH_OFXFONTSTASH:{
					ofRectangle r = font->getBBox(total, RUI_NOTIFICATION_FONTSIZE, 0, 0);
					float diff = floor(RUI_NOTIFICATION_LINEHEIGHT - r.height);
					ofDrawRectangle(x + r.width + r.x + 4, yy + r.y - diff / 2, 40, RUI_NOTIFICATION_LINEHEIGHT);
				}break;
#endif

#ifdef USE_OFX_FONTSTASH2
				case RENDER_WITH_OFXFONTSTASH2:{
					ofRectangle r = font2->getTextBounds(total, ofxFontStash2::Style("mono", RUI_NOTIFICATION_FONTSIZE, ofGetStyle().color), 0, 0);
					float diff = floor(RUI_NOTIFICATION_LINEHEIGHT - r.height);
					ofDrawRectangle(x + r.width + r.x + 4, yy + r.y - diff / 2, 40, RUI_NOTIFICATION_LINEHEIGHT);
				}break;
#endif

#ifdef USE_OFX_SLUG
				case RENDER_WITH_OFXSLUG:
					ofDrawRectangle(xx, yyy, 40, RUI_NOTIFICATION_LINEHEIGHT); break;
#endif
				default:break;
			}
			ofPopStyle();
		}
		if(it->second.range){ //draw slider
			int sliderW = 80;
			int pad = 9;
			int knobW = 6;
			int markH = 2;
			int voff = (RUI_NOTIFICATION_LINEHEIGHT - knobW) / 2;
			ofSetColor(0);
			ofDrawRectangle(xx, yyy, sliderW, RUI_NOTIFICATION_LINEHEIGHT);
			ofSetColor(45);
			ofDrawRectangle(xx + pad, yyy + pad, sliderW - 2 * pad, RUI_NOTIFICATION_LINEHEIGHT - 2 * pad);
			ofSetColor(bgColor);
			ofDrawLine(xx + sliderW/2, yyy + RUI_NOTIFICATION_LINEHEIGHT / 2 + markH, xx + sliderW/2,  yyy + RUI_NOTIFICATION_LINEHEIGHT / 2 - markH );
			ofDrawRectangle(xx + pad - knobW/2 + (sliderW - 2 * pad) * ofClamp(it->second.pct, 0, 1), yyy + voff, knobW , knobW );

		}
		yy -= box.height;
	}

	auto it2 = paramWatchOrder.begin();
	while(it2 != paramWatchOrder.end()){
		string & name = it2->second;
		const auto & watch = paramWatch[name];
		auto box = drawStringWithBox( "[" + name + "] " + watch.value,
									 x, yy, watch.bgColor, watch.color );
		yy -= box.height;
		++it2;
	}

	auto it3 = variableWatchOrder.rbegin();
	while(it3 != variableWatchOrder.rend()){
		string & name = it3->second;
		const auto & watch = variableWatch[name];
		auto box = drawStringWithBox( "*(" + name + ") = " + watch.value,
									 x, yy, watch.bgColor, watch.color, 11, 12 );
		yy -= box.height;
		++it3;
	}
	flushText();
};

void ofxRemoteUISimpleNotifications::flushText(){
	#ifdef USE_OFX_FONTSTASH
	if(font) fontStashBatch.flush(*font);
	#endif
	#ifdef USE_OFX_SLUG
	// Each box owns its row, so all backgrounds and widgets can precede one text batch.
	if(!slugLines.empty()){
		slugFont->drawPositionedLines(slugLines);
		slugLines.clear();
	}
	#endif
}

void ofxRemoteUISimpleNotifications::addNotification(const string & msg){
	SimpleNotification n;
	n.msg = msg;
	n.time = screenTime;
	notifications.emplace_back(n);
};

void ofxRemoteUISimpleNotifications::addLogLine(const string & msg, bool merge){

	bool found = false;
	if(merge){
		for(size_t i = 0; i < logLines.size(); i++){
			if(logLines[i].logLine == msg){
				logLines[i].repeatCount++;
				logLines[i].time = logScreenTime; //update
				logLines[i].highlight = 1.0;
				found = true;
				break;
			}
		}
	}
	if(!found || !merge){
		LogLineNotification n;
		n.logLine = msg;
		n.time = logScreenTime;
		n.repeatCount = 1;
		n.highlight = 1.0;
		//logLines.emplace_back(n);
		logLines.insert(logLines.begin(), n);

	}
};


void ofxRemoteUISimpleNotifications::addParamUpdate(const string & paramName, const RemoteUIParam & p, const ofColor & bgColor, const ofColor & paramC){
	ParamNotification n;
	n.color = paramC;
	n.bgColor = bgColor;
	n.value = p.getValueAsString();
	n.time = screenTime;
	switch(p.type){
		case REMOTEUI_PARAM_FLOAT:
			n.rangeMin = p.minFloat; n.rangeMax = p.maxFloat;
			n.pct = ofMap(p.floatVal, p.minFloat, p.maxFloat, 0, 1);
			n.range = true;
			if(n.value.size() < 10){
				for(size_t i = 0; i < n.value.size() - 10; i++){
					n.value += " ";
				}
			}
			break;
		case REMOTEUI_PARAM_INT:
			n.rangeMin = p.minInt; n.rangeMax = p.maxInt;
			n.pct = ofMap(p.intVal, p.minInt, p.maxInt, 0, 1);
			n.range = true;
			break;
		default:
			n.range = false;
			break;
	}
	paramNotifications[paramName] = n;
};

void ofxRemoteUISimpleNotifications::addParamWatch(const string &paramName, const  string& paramValue, const ofColor & paramC){
	ParamNotification n;
	n.color = paramC;
	n.bgColor = ofColor(0);
	n.value = paramValue;
	n.time = screenTime;
	n.range = false;
	if(paramWatch.find(paramName) == paramWatch.end()){
		paramWatchOrder[paramWatchOrder.size()] = paramName;
	}
	paramWatch[paramName] = n;
};

void ofxRemoteUISimpleNotifications::removeParamWatch(const string & paramName){
	auto it = paramWatch.find(paramName);
	if(it != paramWatch.end()){
		paramWatch.erase(it);
		map<int, string> remaining;
		for (const auto &entry : paramWatchOrder) {
			if (entry.second != paramName) remaining[remaining.size()] = entry.second;
		}
		paramWatchOrder.swap(remaining);
	}
}

void ofxRemoteUISimpleNotifications::removeAllParamWatches(){
	paramWatch.clear();
	paramWatchOrder.clear();
}

void ofxRemoteUISimpleNotifications::addVariableWatch(const string &paramName, const string& paramValue, const ofColor & paramC){
	ParamNotification n;
	n.color = paramC;
	n.bgColor = ofColor(0,190);
	n.value = paramValue;
	n.time = screenTime;
	n.range = false;
	if(variableWatch.find(paramName) == variableWatch.end()){
		variableWatchOrder[variableWatchOrder.size()] = paramName;
	}
	variableWatch[paramName] = n;
};


#ifdef USE_OFX_FONTSTASH
void ofxRemoteUISimpleNotifications::drawUiWithFontStash(ofxFontStash * font_){
	fontRenderer = RENDER_WITH_OFXFONTSTASH;
	font = font_;
}
#endif

#ifdef USE_OFX_FONTSTASH2
void ofxRemoteUISimpleNotifications::drawUiWithFontStash2(ofxFontStash2::Fonts * font2_){
	fontRenderer = RENDER_WITH_OFXFONTSTASH2;
	font2 = font2_;
}
#endif

#ifdef USE_OFX_SLUG
void ofxRemoteUISimpleNotifications::drawUiWithSlug(ofxSlug *font){
	fontRenderer = RENDER_WITH_OFXSLUG;
	slugFont = font;
}
#endif

void ofxRemoteUISimpleNotifications::drawUiWithBitmapFont(){
	fontRenderer = RENDER_WITH_OF_BITMAP_FONT;
}

void ofxRemoteUISimpleNotifications::setNotificationScreenTime(float t){
	screenTime = t;
}

void ofxRemoteUISimpleNotifications::setLogNotificationScreenTime(float t){
	logScreenTime = t;
}

ofRectangle ofxRemoteUISimpleNotifications::drawStringWithBox(const string & text, int x, int y, const ofColor& background, const ofColor& foreground, float fontSize, float lineH){

	switch (fontRenderer) {
		case RENDER_WITH_OF_BITMAP_FONT:{
			ofDrawBitmapStringHighlight(text, x, y, background, foreground);
		}break;

#ifdef USE_OFX_FONTSTASH
		case RENDER_WITH_OFXFONTSTASH:{
			const auto ink = font->getBBox(text, fontSize, x, y);
			ofRectangle r = ink;
			float diff = floor(lineH - r.height);
			r.x = x - 4;
			r.y -= diff * 0.5f;
			r.width += diff + 2;
			r.height += diff;
			r.height = ceil(r.height);
			// A later background can cover a preceding row's text.
			if(!fontStashBatch.empty() && r.getBottom() + 1 >= fontStashTextTop) flushText();
			ofPushStyle();
			ofSetColor(background);
			ofDrawRectangle(r);
			const bool batchWasEmpty = fontStashBatch.empty();
			if(text.find('\n') != std::string::npos || !fontStashBatch.queue(*font, text, fontSize, x, y, foreground)){
				flushText();
				ofSetColor(foreground);
				font->draw(text, fontSize, x, y);
			}else{
				fontStashTextTop = batchWasEmpty ? ink.getTop() : std::min(fontStashTextTop, ink.getTop());
			}
			ofPopStyle();
			return r;
		}break;
#endif

#ifdef USE_OFX_FONTSTASH2
		case RENDER_WITH_OFXFONTSTASH2:{
			ofxFontStash2::Style s = ofxFontStash2::Style("mono", fontSize, foreground);
			ofRectangle r = font2->getTextBounds(text, s, x, y);
			float diff = floor(lineH - r.height);
			r.x = x - 4;
			r.y -= diff * 0.5f;
			r.width += diff + 2;
			r.height += diff;
			r.height = ceil(r.height);
			ofPushStyle();
			ofSetColor(background);
			ofDrawRectangle(r);
			font2->draw(text, s, x, y);
			ofPopStyle();
			return r;
		}break;
#endif

#ifdef USE_OFX_SLUG
		case RENDER_WITH_OFXSLUG:{
			const ofxSlug::Style style("mono", fontSize, foreground);
			auto layout = slugFont->layoutLines(slugFont->parseText(text, style), std::numeric_limits<float>::infinity());
			const auto ink = slugFont->getTextBounds(text, style, 0, 0);
			const float bottom = y + 4;
			// Multiline messages grow up from the bottom of their row.
			const float baseline = std::floor(bottom - std::max(4.0f, ink.getBottom() + 2.0f));
			const float top = std::floor(std::min(bottom - lineH, baseline + ink.getTop() - 2.0f));
			const float left = x + std::min(0.0f, ink.getLeft()) - 4.0f;
			float width = ink.getRight();
			float lineY = layout.lines.empty() ? baseline : baseline - layout.lines.front().maxSize;
			for(auto &line : layout.lines){
				width = std::max(width, line.width);
				slugLines.push_back({float(x), lineY + line.maxSize, std::move(line.items)});
				lineY += line.height;
			}
			ofRectangle box(left, top, x + width + 4.0f - left, bottom - top);
			ofPushStyle();
			ofSetColor(background);
			ofDrawRectangle(box);
			ofPopStyle();
			return box;
		}
#endif
		default:break;
	}
	return {float(x), float(y), 0, RUI_NOTIFICATION_LINEHEIGHT};
}

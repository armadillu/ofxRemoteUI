// Included by ofxRemoteUIServer.cpp so existing projects with explicit source lists
// build the renderer without adding a new translation unit.
#include "ofxRemoteUIBuiltInClient.h"
#include <cfloat>

namespace {
constexpr float classicColorShadowOffset = 1.f;
constexpr float classicColorSwatchHeight = .85f;
constexpr float classicColumnGutter = 6.f;
constexpr float classicLabelGap = 4.f;
constexpr float classicValuePadding = 2.f;
}

ofxRemoteUIBuiltInClient::ofxRemoteUIBuiltInClient(){
	uiLines.setMode(OF_PRIMITIVE_LINES);
}

void ofxRemoteUIBuiltInClient::update(float elapsed){
	uiAlpha += 0.3f * elapsed;
	if(uiAlpha > 1.0f) uiAlpha = 1.0f;
	xOffset = 0.3f * xOffsetTarget + 0.7f * xOffset;
}

ofVec2f ofxRemoteUIBuiltInClient::defaultNotificationPosition() const {
	int height = customScreenHeight < 0 ? ofGetHeight() : customScreenHeight;
	return ofVec2f(8 / uiScale, (height - 9) / uiScale);
}

void ofxRemoteUIBuiltInClient::scrollColumns(int columns){
	xOffsetTarget = ofClamp(xOffsetTarget + columns * uiColumnWidth, -FLT_MAX, 4 * uiColumnWidth);
}

#ifdef USE_OFX_FONTSTASH
void ofxRemoteUIBuiltInClient::drawUiWithFontStash(const std::string &fontPath, float fontSize_, ofxRemoteUISimpleNotifications &onScreenNotifications){

	if(!ofIsGLProgrammableRenderer()){
		fontRenderer = RENDER_WITH_OFXFONTSTASH;
		fontFile = ofToDataPath(fontPath, true);
		fontSize = fontSize_;
		font = ofxFontStash();
		font.setup(fontFile, 1.0, 512, false, 0, uiScale);
		onScreenNotifications.drawUiWithFontStash(&font);
		ofRectangle r = font.getBBox("M", fontSize, 0, 0);
		lineH = ceil(r.height * 1.75);
		charW = r.width;
		updateColumnMetrics();
		clearLayout();
	}else{
		ofLogError("ofxRemoteUIServer") << "Can't use ofxFontStash with the Programmable Renderer!";
	}
}

#endif

#ifdef USE_OFX_FONTSTASH2
void ofxRemoteUIBuiltInClient::drawUiWithFontStash2(const std::string &fontPath, float fontSize_, ofxRemoteUISimpleNotifications &onScreenNotifications){
	fontRenderer = RENDER_WITH_OFXFONTSTASH2; fontSize2 = fontSize_; fontStashFile2 = fontPath;
	font2 = ofxFontStash2::Fonts();
	font2.setup();
	font2.addFont("mono", ofToDataPath(fontStashFile2, true));
	onScreenNotifications.drawUiWithFontStash2(&font2);
	ofxFontStash2::Style style = ofxFontStash2::Style("mono", fontSize2);
	ofRectangle r = font2.getTextBounds("Mp", style, 0, 0);
	charW = r.width;
	lineH = ceil(r.height * 1.25);
	updateColumnMetrics();
	clearLayout();
}
#endif

#ifdef USE_OFX_SLUG
void ofxRemoteUIBuiltInClient::drawUiWithSlug(const std::string &fontPath, float fontSize, ofxRemoteUISimpleNotifications &onScreenNotifications){
	if(!std::isfinite(fontSize) || fontSize <= 0){
		ofLogError("ofxRemoteUIServer") << "ofxSlug requires a positive font size";
		return;
	}
	// Include the Latin-1 glyphs and the ellipsis used by the color component indicator.
	std::string glyphs;
	for(uint32_t codepoint = 32; codepoint <= 255; ++codepoint) ofUTF8Append(glyphs, codepoint);
	glyphs += "…";
	if(!slugFont.addFont("mono", fontPath, glyphs)) return;

	const ofxSlug::Style style("mono", fontSize);
	const auto bounds = slugFont.getTextBounds("Mp", style, 0, 0);
	const float emAdvance = slugFont.parseText("M", style).front().advance;
	charW = emAdvance > 0 ? emAdvance : fontSize * 0.5f;
	lineH = std::ceil(std::max(bounds.height * 1.25f, fontSize * 1.2f));
	slugFontSize = fontSize;
	fontRenderer = RENDER_WITH_OFXSLUG;
	updateColumnMetrics();
	onScreenNotifications.drawUiWithSlug(&slugFont);
	clearLayout();
}

void ofxRemoteUIBuiltInClient::queueSlugText(const std::string &text, float x, float baseline, float maxWidth){
	if(text.empty()) return;
	const ofxSlug::Style style("mono", slugFontSize, ofGetStyle().color);
	if(style.color.a == 0) return;
	auto items = slugFont.parseText(text, style);
	if(maxWidth >= 0.f){
		float advance = 0.f;
		auto end = items.begin();
		while(end != items.end() && advance + end->advance <= maxWidth){
			advance += end->advance;
			++end;
		}
		if(end != items.end()){
			items.erase(end, items.end());
			auto ellipsis = slugFont.parseText("…", style);
			const float ellipsisWidth = ellipsis.front().advance;
			if(ellipsisWidth > 0 && ellipsisWidth <= maxWidth){
				while(!items.empty() && advance + ellipsisWidth > maxWidth){
					advance -= items.back().advance;
					items.pop_back();
				}
				items.push_back(std::move(ellipsis.front()));
			}
		}
	}
	if(text.find_first_of("\r\n\t") == std::string::npos){
		slugLines.push_back({x, baseline, std::move(items)});
		return;
	}

	// Preserve repeated spaces for the preset and color indicators.
	const float tabStop = slugFont.parseText(" ", style).front().advance * std::max(1, slugFont.tabWidth);
	slugLines.push_back({x, baseline, {}});
	float width = 0;
	for(auto &item : items){
		if(item.text == "\r") continue;
		if(item.text == "\n"){
			baseline += lineH;
			width = 0;
			slugLines.push_back({x, baseline, {}});
			continue;
		}
		if(item.text == "\t" && tabStop > 0){
			const float nextTab = (std::floor(width / tabStop + 0.0001f) + 1.0f) * tabStop;
			item.advance = nextTab - width;
		}
		width += item.advance;
		slugLines.back().items.push_back(std::move(item));
	}
}
#endif

void ofxRemoteUIBuiltInClient::flushText(){
	#ifdef USE_OFX_FONTSTASH
	fontStashBatch.flush(font);
	#endif
	#ifdef USE_OFX_SLUG
	if(!slugLines.empty()){
		slugFont.drawPositionedLines(slugLines);
		slugLines.clear();
	}
	#endif
}

void ofxRemoteUIBuiltInClient::drawUiWithBitmapFont(ofxRemoteUISimpleNotifications &onScreenNotifications){
	fontRenderer = RENDER_WITH_OF_BITMAP_FONT;
	onScreenNotifications.drawUiWithBitmapFont();
	charW = 8;
	lineH = ruiLineH;
	updateColumnMetrics();
	clearLayout();
}


void ofxRemoteUIBuiltInClient::drawString(const std::string & text, const ofVec2f & pos){
	drawString(text, pos.x, pos.y);
}

void ofxRemoteUIBuiltInClient::drawString(const std::string & text, float x, float y){

	switch (fontRenderer) {

		case RENDER_WITH_OF_BITMAP_FONT: ofDrawBitmapString(text, x, y + 1);
			break;

		#ifdef USE_OFX_FONTSTASH
		case RENDER_WITH_OFXFONTSTASH:{
			const float baseline = y + lineH * 0.135f;
			if(!fontStashBatch.queue(font, text, fontSize, x, baseline, ofGetStyle().color)){
				flushText();
				font.drawMultiLine(text, fontSize, x, baseline);
			}
		}break;
		#endif

		#ifdef USE_OFX_FONTSTASH2
		case RENDER_WITH_OFXFONTSTASH2:{
			ofxFontStash2::Style style = ofxFontStash2::Style("mono", fontSize2, ofGetStyle().color);
			font2.drawColumnNVG(text, style, x, y + lineH * 0.125, ofGetWidth());
		}break;
		#endif
		#ifdef USE_OFX_SLUG
		case RENDER_WITH_OFXSLUG: queueSlugText(text, x, y + lineH * 0.125f); break;
		#endif
		default:break;
	}
}

void ofxRemoteUIBuiltInClient::drawFittedText(const std::string &text, float x, float y, float width){
	if(width <= 0.f) return;
	const auto line = text.substr(0, text.find_first_of("\r\n\t"));
	#ifdef USE_OFX_SLUG
	if(fontRenderer == RENDER_WITH_OFXSLUG){
		queueSlugText(line, x, y + lineH * 0.125f, width);
		return;
	}
	#endif


	if(measureTextRight(line) <= width){
		drawString(line, x, y);
		return;
	}

	const std::string ellipsis = measureTextRight("...") <= width ? "..." : "";
	std::string fitted;
	for(auto codepoint : ofUTF8Iterator(line)){
		const auto next = ofUTF8ToString(codepoint);
		if(measureTextRight(fitted + next + ellipsis) > width) break;
		fitted += next;
	}
	drawString(fitted + ellipsis, x, y);
}

float ofxRemoteUIBuiltInClient::measureTextRight(const std::string &text){
	#ifdef USE_OFX_SLUG
	if(fontRenderer == RENDER_WITH_OFXSLUG){
		const ofxSlug::Style style("mono", slugFontSize);
		return slugFont.getTextBounds(text, style, 0.f, 0.f).getRight();
	}
	#endif
	#ifdef USE_OFX_FONTSTASH
	if(fontRenderer == RENDER_WITH_OFXFONTSTASH) return font.getBBox(text, fontSize, 0, 0).getRight();
	#endif
	#ifdef USE_OFX_FONTSTASH2
	if(fontRenderer == RENDER_WITH_OFXFONTSTASH2){
		const ofxFontStash2::Style style("mono", fontSize2);
		return font2.getTextBounds(text, style, 0, 0).getRight();
	}
	#endif
	return text.size() * charW;
}

void ofxRemoteUIBuiltInClient::updateColumnMetrics(){
	char sample[] = "[000,000,000,000]";
	float colorValueWidth = 0.f;
	for(char digit = '0'; digit <= '9'; ++digit){
		for(char &ch : sample){
			if(ch >= '0' && ch <= '9') ch = digit;
		}
		colorValueWidth = std::max(colorValueWidth, measureTextRight(sample));
	}
	valueColumnWidth = std::ceil(colorValueWidth + classicColorShadowOffset + classicValuePadding);
	minimumLabelTextWidth = measureTextRight(">>*M...");
}

void ofxRemoteUIBuiltInClient::updateColumnWidth(int screenWidth){
	const float swatchWidth = 1.f + lineH * classicColorSwatchHeight;
	const int minimum = std::ceil(minimumLabelTextWidth + swatchWidth + classicLabelGap +
		valueColumnWidth + classicColumnGutter);

	// Keep the RGBA field and space for a clipped label even in narrower windows.
	const float visibleWidth = std::floor(screenWidth / uiScale - lineH * 3.f);
	const float maximum = std::max(float(minimum), visibleWidth);
	const int width = static_cast<int>(ofClamp(requestedColumnWidth, minimum, maximum));
	if(width != uiColumnWidth){
		uiColumnWidth = width;
		clearLayout();
	}
}

void ofxRemoteUIBuiltInClient::setCustomDrawPos(int x, int y){
	customPos.x = x;
	customPos.y = y;
}

void ofxRemoteUIBuiltInClient::draw(const View &view, ofxRemoteUISimpleNotifications &notifications, int x, int y){
	const bool showNotifications = !view.showUI || uiAlpha < 1.0f;
	if(!view.showUI && (!view.drawNotifications ||
		(notifications.empty() && view.paramsToWatch.empty() && view.varWatches.empty()))) return;

	ofSetupScreen();
	ofPushStyle();
	ofPushMatrix();
	ofTranslate(customPos.x, customPos.y);
	ofScale(uiScale, uiScale);
	ofSetDrawBitmapMode(OF_BITMAPMODE_SIMPLE);
	ofEnableBlendMode(OF_BLENDMODE_ALPHA);
	ofSetRectMode(OF_RECTMODE_CORNER);
	ofFill();

	if(view.showUI){
		const int screenW = customScreenWidth < 0 ? ofGetWidth() : customScreenWidth;
		const int screenH = customScreenHeight < 0 ? ofGetHeight() : customScreenHeight;
		drawOverlay(view, screenW, screenH);
	}
	if(showNotifications && view.drawNotifications){
		drawNotifications(view, notifications, x, y);
	}

	ofPopMatrix();
	ofPopStyle();
}

void ofxRemoteUIBuiltInClient::drawOverlay(const View &view, int screenW, int screenH){
	if(screenW != layoutScreenWidth || screenH != layoutScreenHeight){
		clearLayout();
		layoutScreenWidth = screenW;
		layoutScreenHeight = screenH;
	}
	const std::vector<std::string> noPresets;
	auto presetsForGroup = [&](const std::string &group) -> const std::vector<std::string> & {
		auto found = view.groupPresets.find(group);
		return found == view.groupPresets.end() ? noPresets : found->second;
	};


	int padding = lineH * 1.5;
	int x = padding;
	int initialY = lineH * 2;
	int y = initialY;
	updateColumnWidth(screenW);
	int colw = uiColumnWidth;
	const float rowWidth = colw - classicColumnGutter;
	const float valOffset = rowWidth - valueColumnWidth;
	const float valueTextWidth = valueColumnWidth - classicValuePadding;
	int spacing = lineH;
	int bottomBarHeight = lineH * 4.25;
	// Bitmap text advances 13.6 pixels between footer lines, tighter than the parameter rows.
	if(fontRenderer == RENDER_WITH_OF_BITMAP_FONT) bottomBarHeight = lineH * 3.65f;
	#ifdef USE_OFX_SLUG
	if(fontRenderer == RENDER_WITH_OFXSLUG) bottomBarHeight = lineH * 5.25f;
	#endif
	int frameNum = ofGetFrameNum();
	const bool blinkOn = (ofGetElapsedTimeMillis() * 20 / 1000) % 2 == 0;

	//bottom bar
	if (uiAlpha > 0.99 || view.showDuringEdits){
		ofSetColor(11, 245);
		ofDrawRectangle(0,0, screenW / uiScale, screenH / uiScale);
		ofSetColor(44, 245);
		ofDrawRectangle(0,screenH / uiScale - bottomBarHeight, screenW / uiScale, bottomBarHeight );

		std::string reachableAt = "Server reachable at " + view.computerIP + ":" + ofToString(view.port) + " (OSC)";
		#ifndef NO_RUI_WEB_INTERFACE
		reachableAt += " http://" + view.computerIP + ":" + ofToString(view.webPort) + " (WebGUI)";
		#endif

		ofSetColor(255);
		std::string instructions = "ofxRemoteUI built in client. " + reachableAt +
		"\nPress 's' to save current config, 'S' to save a preset, 'DEL' to delete one.\n" +
		"Press 'r' to restore all params's launch state. '+'/'-' to set UI Scale. 'N' to toggle screen notif.\n" +
		"Press Arrow Keys to edit values. SPACEBAR + Arrow Keys for bigger increments. '['/']' to resize columns.\n" +
		"','/'.' to scroll. 'w' to toggle watch. 'TAB' to hide. 'RETURN' to cycle RGBA comp.";
		#ifndef NO_RUI_WEB_INTERFACE
		instructions += " Press 'c' to launch a web client.";
		#endif

		drawString(instructions,
				   charW * 1.5,
				   screenH / uiScale - bottomBarHeight + lineH * 0.65);
	}

	//preset selection / top bar
	flushText();
	ofSetColor(64);
	ofDrawRectangle(0 , 0, screenW / uiScale, lineH);
	ofColor textBlinkC ;
	if(blinkOn) textBlinkC = ofColor(0,0);
	else textBlinkC = ofColor(255,0,0);

	ofVec2f dpos = ofVec2f(charW * 23, lineH * 0.65);
	if(view.presets.size() > 0 && view.selectedPreset >= 0 && view.selectedPreset < view.presets.size()){

		ofSetColor(180);
		if (view.selectedItem < 0){
			drawString("Press RETURN to load GLOBAL PRESET: \"" + view.presets[view.selectedPreset] + "\"", dpos);
			ofSetColor(textBlinkC);
			drawString("                                     " + view.presets[view.selectedPreset], dpos);
		}else{
			auto key = view.orderedKeys.find(view.selectedItem);
			auto param = key == view.orderedKeys.end() ? view.params.end() : view.params.find(key->second);
			bool groupPresetDisplayed = false;
			if(param != view.params.end() && param->second.type == REMOTEUI_PARAM_SPACER){
				const auto &p = param->second;
				const auto &presets = presetsForGroup(p.group);
				if (view.selectedGroupPreset >= 0 && view.selectedGroupPreset < presets.size()){
					groupPresetDisplayed = true;
					std::string msg = "Press RETURN to load \"" + p.group + "\" GROUP PRESET: \"";
					drawString( msg + presets[view.selectedGroupPreset] + "\"", dpos);
					ofSetColor(textBlinkC);
					std::string padding(msg.length(), ' ');
					drawString(padding + presets[view.selectedGroupPreset], dpos);
				}
			}
			if(!groupPresetDisplayed){
				ofSetColor(180);
				drawString("Selected Preset: NONE", dpos);
			}
		}
	}
	if (view.selectedItem != -1) ofSetColor(255);
	else ofSetColor(textBlinkC);
	drawString("+ PRESET SELECTION: ", charW * 3,  dpos.y);

	// The parameters use a separate horizontal scrolling transform.
	flushText();
	int linesInited = uiLines.getNumVertices() > 0 ;
	ofPushMatrix();

	if(uiAlpha > 0.99 || view.showDuringEdits){

		ofTranslate(xOffset, 0);

		ofSetColor(32);
		ofSetLineWidth(1);
		uiLines.draw();

		//param list
		for(const auto &entry : view.orderedKeys){
			const int i = entry.first;
			const auto &key = entry.second;
			auto param = view.params.find(key);
			if(param == view.params.end()) continue;
			const RemoteUIParam &p = param->second;
			const float valueX = x + valOffset;

			if(p.type == REMOTEUI_PARAM_SPACER){
				flushText();
				ofColor c = ofColor(p.r, p.g, p.b);
				ofSetColor(c * 0.3);
				ofDrawRectangle(x , -spacing + y + spacing * 0.33, rowWidth, spacing);
			}
			if (view.selectedItem != i){
				ofSetColor(p.r, p.g, p.b);
			}else{
				if(blinkOn) ofSetColor(255);
				else ofSetColor(255,0,0);
			}

			if(p.type != REMOTEUI_PARAM_SPACER){
				std::string sel = (view.selectedItem == i) ? ">>" : "  ";
				const bool watched = std::find(view.paramsToWatch.begin(), view.paramsToWatch.end(), key) != view.paramsToWatch.end();
				const float swatchWidth = p.type == REMOTEUI_PARAM_COLOR ? 1.f + spacing * classicColorSwatchHeight : 0.f;
				drawFittedText(sel + (watched ? "*" : " ") + key, x, y, valOffset - swatchWidth - classicLabelGap);
			}else{
				const float titleWidth = presetsForGroup(p.group).empty() ? rowWidth : valOffset;
				drawFittedText("+ " + p.stringVal, x, y, titleWidth - classicLabelGap);
			}

			switch (p.type) {
				case REMOTEUI_PARAM_FLOAT:
					drawFittedText(ofToString(p.floatVal), valueX, y, valueTextWidth);
					break;
				case REMOTEUI_PARAM_ENUM: {
					int index = p.intVal - p.minInt;
					if (index >= 0 && index < p.enumList.size()) {
						drawFittedText(p.enumList[index], valueX, y, valueTextWidth);
					}else {
						drawFittedText(ofToString(p.intVal), valueX, y, valueTextWidth);
					}
				}break;
				case REMOTEUI_PARAM_INT:
					drawFittedText(ofToString(p.intVal), valueX, y, valueTextWidth);
					break;
				case REMOTEUI_PARAM_BOOL:
					drawFittedText(p.boolVal ? "true" : "false", valueX, y, valueTextWidth);
					break;
				case REMOTEUI_PARAM_STRING:
					drawFittedText(p.stringVal, valueX, y, valueTextWidth);
					break;
				case REMOTEUI_PARAM_COLOR:{
					flushText();
					ofPushStyle();
					ofSetColor(p.redVal, p.greenVal, p.blueVal, p.alphaVal);
					ofDrawRectangle(valueX - 1, y - spacing * 0.6, -spacing * classicColorSwatchHeight, spacing * classicColorSwatchHeight);
					char aux[200];
					sprintf(aux, "[%0*d,%0*d,%0*d,%0*d]", 3, p.redVal, 3, p.greenVal, 3, p.blueVal, 3, p.alphaVal);
					ofSetColor(0); //shadow
					drawString(aux, valueX + classicColorShadowOffset, y + 1);
					ofSetColor(255);
					drawString(aux, valueX, y);
					if(view.selectedItem == i){
						ofSetColor(textBlinkC);
						switch (view.selectedColorComp) {
							case 0: drawString(" ___", valueX, y + 4); break;
							case 1: drawString("     ___", valueX, y + 4); break;
							case 2: drawString("         ___", valueX, y + 4); break;
							case 3: drawString("             ___", valueX, y + 4); break;
						}
					}
					ofPopStyle();
					}break;
				case REMOTEUI_PARAM_SPACER:{
					const auto &presets = presetsForGroup(p.group);
					int howMany = presets.size();

					if (view.selectedItem == i){ //selected
						if (view.selectedGroupPreset < howMany && view.selectedGroupPreset >= 0){
							drawFittedText(presets[view.selectedGroupPreset], valueX, y, valueTextWidth);
						}
					}else{ //not selected
						if(howMany > 0 ){
							drawFittedText("(" + ofToString(howMany) + ")", valueX, y, valueTextWidth);
						}
					}
					}break;
				default: printf("weird RemoteUIParam at draw()!\n"); break;
			}
			if(!linesInited){
				uiLines.addVertex(ofVec3f(x, y + spacing * 0.33));
				uiLines.addVertex(ofVec3f(x + rowWidth, y + spacing * 0.33));
			}
			y += spacing;
			if (y > screenH / uiScale - padding * 0.5 - bottomBarHeight){
				x += colw;
				y = initialY;
			}
		}
	}

	flushText();
	//tiny clock top left
	if (uiAlpha < 1.0 && !view.showDuringEdits){
		ofMesh m;
		int step = 20;
		m.setMode(OF_PRIMITIVE_TRIANGLE_FAN);
		ofVec3f origin = ofVec3f(charW * 1.5, lineH * 0.5); //rect is 22
		m.addVertex(origin);
		float r = lineH * 0.4;
		float ang;
		float lim = 360.0f * (1.0f - uiAlpha);
		for(ang = 0; ang < lim; ang += step){
			m.addVertex( origin + ofVec3f( r * cosf((-90.0f + ang) * DEG_TO_RAD),
										  r * sinf((-90.0f + ang) * DEG_TO_RAD)));
		}
		float lastBit = lim - ang;
		m.addVertex( origin + ofVec3f( r * cosf((-90.0f + ang + lastBit) * DEG_TO_RAD),
									  r * sinf((-90.0f + ang + lastBit) * DEG_TO_RAD)));
		ofSetColor(128);
		m.draw();
	}

	ofPopMatrix();

	//clearly draw the corners - helpful when in multi monitor setups to see if we are cropping
	float ts = 7 * uiScale;
	ofSetColor((frameNum * 20)%255);
	ofDrawTriangle(0, 0, ts, 0, 0, ts);
	ofDrawTriangle(screenW / uiScale, 0, screenW / uiScale - ts, 0, screenW / uiScale, ts);
	ofDrawTriangle(0, screenH / uiScale, ts, screenH / uiScale, 0, screenH / uiScale - ts);
	ofDrawTriangle(screenW / uiScale, screenH / uiScale, screenW / uiScale - ts, screenH / uiScale, screenW / uiScale, screenH / uiScale - ts);
}

void ofxRemoteUIBuiltInClient::drawNotifications(const View &view, ofxRemoteUISimpleNotifications &onScreenNotifications, int x, int y){
	#if( defined(USE_OFX_TIME_MEASUREMENTS) && !defined(TIME_MEASUREMENTS_DISABLED))
	ofxTimeMeasurements * tm = TIME_SAMPLE_GET_INSTANCE();
	if (tm->getEnabled()) {
		if (tm->getDrawLocation() == TIME_MEASUREMENTS_BOTTOM_LEFT) {
			float scale = tm->getUiScale();
			ofTranslate(0, scale * (-tm->getHeight() - 10 - tm->getPlotsHeight()));
		}
		if (tm->getDrawLocation() == TIME_MEASUREMENTS_BOTTOM_RIGHT) {
			float scale = tm->getUiScale();
			ofTranslate(0, scale * (-10 - tm->getPlotsHeight()));
		}
	}
	#endif
	for(const auto &name : view.paramsToWatch){
		auto param = view.params.find(name);
		if(param == view.params.end()) continue;
		const RemoteUIParam &p = param->second;
		onScreenNotifications.addParamWatch(name, p.getValueAsStringFromPointer(), ofColor(p.r, p.g, p.b, 255));
	}

	ofColor transp = ofColor(0,0,0,0);
	for(const auto &w : view.varWatches){ // add watches
		onScreenNotifications.addVariableWatch(w.first, w.second.getValueAsString(), (w.second.color == transp) ? ofColor(0, 190) : w.second.color );
	}
	onScreenNotifications.draw(x, y);
}

void ofxRemoteUIBuiltInClient::setColumnWidth(int w){
	requestedColumnWidth = w;
	if(layoutScreenWidth > 0) updateColumnWidth(layoutScreenWidth);
}

void ofxRemoteUIBuiltInClient::adjustColumnWidth(int delta){
	setColumnWidth(uiColumnWidth + delta);
}

void ofxRemoteUIBuiltInClient::setScale(float s, ofxRemoteUISimpleNotifications &onScreenNotifications){
	if(fabs(s - uiScale) > FLT_EPSILON){
		uiScale = s;
		#ifdef USE_OFX_FONTSTASH
		if(fontRenderer == RENDER_WITH_OFXFONTSTASH){ //re-create font with higher uiscale
			drawUiWithFontStash(fontFile, fontSize, onScreenNotifications);
		}
		#endif
		#ifdef USE_OFX_FONTSTASH2
		if(fontRenderer == RENDER_WITH_OFXFONTSTASH2){ //re-create font with higher uiscale
			drawUiWithFontStash2(fontStashFile2, fontSize2, onScreenNotifications);
		}
		#endif
		clearLayout();
	}
}


void ofxRemoteUIBuiltInClient::setScreenHeight(int h){
	if(customScreenHeight != h) clearLayout();
	customScreenHeight = h;
}


void ofxRemoteUIBuiltInClient::setScreenWidth(int w){
	if(customScreenWidth != w) clearLayout();
	customScreenWidth = w;
}

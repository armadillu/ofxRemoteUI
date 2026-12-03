#include "ofApp.h"

int main(){
	#ifdef USE_OFX_SLUG
	ofGLWindowSettings settings;
	settings.setSize(1024, 768);
	settings.setGLVersion(3, 3);
	ofCreateWindow(settings);
	#else
	ofSetupOpenGL(1024, 768, OF_WINDOW);
	#endif

	ofRunApp(new ofApp());
}

#import <Cocoa/Cocoa.h>
#include "ClientPaths.h"

std::string ClientPaths::fileDialog(const char *title, const char *saveName) {
	@autoreleasepool {
		NSSavePanel *panel = saveName ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
		panel.title = [NSString stringWithUTF8String:title];
		if (saveName) panel.nameFieldStringValue = [NSString stringWithUTF8String:saveName];
		if ([panel runModal] == NSModalResponseOK && panel.URL) return panel.URL.fileSystemRepresentation;
		return {};
	}
}

void ClientPaths::openProjectPage() {
	[[NSWorkspace sharedWorkspace] openURL:[NSURL URLWithString:@"https://github.com/armadillu/ofxRemoteUI"]];
}

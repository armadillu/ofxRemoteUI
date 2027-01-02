#include "ofApp.h"
#include "AboutIconData.h"
#include <GLFW/glfw3.h>
#include <iostream>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

void ofApp::loadAboutIcon() {
	aboutIconLoaded = true;
	int width, height;
	auto *pixels = stbi_load_from_memory(remoteUIAboutIcon, remoteUIAboutIcon_len, &width, &height, nullptr, 4);
	if (!pixels) {
		std::cerr << "Could not decode About icon: " << stbi_failure_reason() << '\n';
		return;
	}
	GLint previous;
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
	glGenTextures(1, &aboutIcon);
	glBindTexture(GL_TEXTURE_2D, aboutIcon);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glBindTexture(GL_TEXTURE_2D, previous);
	stbi_image_free(pixels);
}

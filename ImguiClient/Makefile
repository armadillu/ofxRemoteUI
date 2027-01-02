.DEFAULT_GOAL := Release
OF_ROOT ?= $(if $(wildcard ../../../OpenFrameworks/libs),../../../OpenFrameworks,../../..)
.PHONY: Release Debug clean

ifeq ($(shell uname -s),Darwin)
Release Debug:
	xcodebuild -project ofxRemoteUIClient.xcodeproj -scheme "ofxRemoteUIClient $@" -configuration $@ -destination 'generic/platform=macOS' OF_ROOT="$(abspath $(OF_ROOT))" build
clean:
	xcodebuild -project ofxRemoteUIClient.xcodeproj -scheme "ofxRemoteUIClient Release" clean
else

PLATFORM ?= $(if $(filter Windows_NT,$(OS)),windows,linux)
CONFIG := $(if $(filter Debug,$(MAKECMDGOALS)),Debug,Release)
OBJ := build/$(PLATFORM)/$(CONFIG)
BIN := bin/ofxRemoteUIClient$(if $(filter Debug,$(CONFIG)),_debug)
OSC := $(OF_ROOT)/addons/ofxOsc
PACK := $(OSC)/libs/oscpack/src
XML := ../noOFLibs/ofxXmlSettings
IMGUI := libs/imgui
CPPFLAGS += -DSDL_MAIN_HANDLED -DREMOTEUI_OF_OSC -I../noOFLibs/oscSupport -I$(OF_ROOT)/libs/openFrameworks/utils -I../src -I../noOFLibs -I$(OSC)/src -I$(PACK) -I$(PACK)/osc -I$(PACK)/ip \
	-I$(XML)/src -I$(XML)/libs -I$(IMGUI) -I$(IMGUI)/backends -Ilibs/rtmidi -Ilibs/stb \
	-I"$(OF_ROOT)/libs/json/include" -I"$(OF_ROOT)/libs/utf8/include"
CXXFLAGS += -std=c++20 -pthread -MMD -MP
LDFLAGS += -pthread
ifeq ($(CONFIG),Debug)
CXXFLAGS += -g -O0
else
CXXFLAGS += -Os -DNDEBUG -ffunction-sections -fdata-sections
LDFLAGS += -Wl,--gc-sections -s
endif

ifeq ($(PLATFORM),windows)
BIN := $(BIN)$(if $(filter 1,$(STATIC)),_static).exe
SOCKETS := win32
# oscpack assumes long is 64-bit on x86_64 outside MSVC. MinGW uses LLP64.
OSC_TYPES := $(OBJ)/OscTypes.h
$(OSC_TYPES): $(PACK)/osc/OscTypes.h Makefile
	@mkdir -p $(@D)
	sed -e 's/^typedef long int64;/typedef long long int64;/' -e 's/^typedef unsigned long uint64;/typedef unsigned long long uint64;/' $< > $@
CPPFLAGS += -include $(OSC_TYPES)
CPPFLAGS += -D__WINDOWS_MM__ -DNOMINMAX -DWIN32_LEAN_AND_MEAN
LDLIBS += -lglfw3 -lSDL2 -lopengl32 -lgdi32 -luser32 -lshell32 -lcomdlg32 -lole32 -lwinmm -lws2_32 -liphlpapi
ifeq ($(STATIC),1)
LDFLAGS += -static
LDLIBS += -lsetupapi -loleaut32 -limm32 -lversion -luuid -ldinput8 -ldxguid
endif
else
SOCKETS := posix
PKGS := gtk+-3.0 alsa gl sdl2
GLFW_LIB := $(firstword $(wildcard $(OF_ROOT)/libs/glfw/lib/linux/$(if $(filter arm64 aarch64,$(shell uname -m)),arm64,64)/libglfw3.a))
ifneq ($(GLFW_LIB),)
CPPFLAGS += -I"$(OF_ROOT)/libs/glfw/include"
LDLIBS += $(GLFW_LIB) -ldl -lm
else
PKGS += glfw3
endif
CPPFLAGS += -D__LINUX_ALSA__ $(shell pkg-config --cflags $(PKGS))
LDLIBS += $(shell pkg-config --libs $(PKGS))
endif

DIRS := src ../src $(OSC)/src $(PACK)/osc $(PACK)/ip $(PACK)/ip/$(SOCKETS) $(XML)/src $(XML)/libs \
	$(IMGUI) $(IMGUI)/backends libs/rtmidi
vpath %.cpp $(DIRS)
SOURCES := $(notdir $(wildcard src/*.cpp $(PACK)/osc/*.cpp $(PACK)/ip/*.cpp \
	$(PACK)/ip/$(SOCKETS)/*.cpp $(XML)/src/*.cpp $(XML)/libs/*.cpp $(IMGUI)/*.cpp)) \
	ofxOscMessage.cpp ofxOscBundle.cpp ofxOscReceiver.cpp ofxOscSender.cpp \
	imgui_impl_glfw.cpp imgui_impl_opengl3.cpp RtMidi.cpp ofxRemoteUI.cpp ofxRemoteUIClient.cpp \
	ofxRemoteUINeigbors.cpp RemoteParam.cpp uriencode.cpp
OBJECTS := $(addprefix $(OBJ)/,$(SOURCES:.cpp=.o))

Release Debug: $(BIN)
$(BIN): $(OBJECTS)
	@mkdir -p $(@D)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

.PHONY: revision
src/BuildCommit.h: revision
	@sh update-build-commit.sh
$(OBJ)/ofAppPanels.o $(OBJ)/NativeMacMenu.o: src/BuildCommit.h
$(OBJ)/%.o: %.cpp Makefile $(OSC_TYPES)
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

-include $(OBJECTS:.o=.d)
clean:
	rm -rf build/$(PLATFORM)
ifeq ($(PLATFORM),windows)
	rm -f bin/ofxRemoteUIClient.exe bin/ofxRemoteUIClient_debug.exe bin/ofxRemoteUIClient_static.exe bin/ofxRemoteUIClient_debug_static.exe
else
	rm -f bin/ofxRemoteUIClient bin/ofxRemoteUIClient_debug
endif
endif

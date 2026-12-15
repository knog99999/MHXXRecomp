# iPadOS device build. The game's generated C is linked into the executable.
export DEVELOPER_DIR ?= /Applications/Xcode.app/Contents/Developer
IPAD_MIN := 16.0
IPAD_SDK := $(shell DEVELOPER_DIR="$(DEVELOPER_DIR)" xcrun --sdk iphoneos --show-sdk-path)
ifeq ($(IPAD_SDK),)
$(error iPadOS needs full Xcode with the iPhoneOS SDK. Set DEVELOPER_DIR to Xcode.app/Contents/Developer)
endif
IPAD_FLAGS := -target arm64-apple-ios$(IPAD_MIN) -isysroot "$(IPAD_SDK)" -DMHXX_IPAD
CC := xcrun --sdk iphoneos clang $(IPAD_FLAGS)
CXX := xcrun --sdk iphoneos clang++ $(IPAD_FLAGS)
MACCXX := -std=gnu++17
GENFLAGS += -fPIC
EXE := $(B)/MHXXRecomp
RT_SRC := $(filter-out runtime/platform/ipad.c,$(RT_SRC)) runtime/platform/darwin.c
RT_OBJC := runtime/platform/ipad.m runtime/cloud/cloud.m runtime/cloud/drive.m runtime/cloud/history.m

# Reuse the pinned libraries and the archive checks from the main Makefile.
IPAD_JOBS ?= 5
SDL3_NEED :=
CMAKE_BUILD = cd $(1) && MAKEFLAGS= cmake -S src -B build -DCMAKE_BUILD_TYPE=Release \
                -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64 \
                -DCMAKE_OSX_DEPLOYMENT_TARGET=$(IPAD_MIN) $(2) > configure.log 2>&1 \
                || { tail -25 configure.log; exit 1; }; \
              MAKEFLAGS= cmake --build build --parallel $(IPAD_JOBS) $(3) > build.log 2>&1 || { tail -30 build.log; exit 1; }
FFMPEG_CC := "xcrun --sdk iphoneos clang"
FFMPEG_CONF += --enable-cross-compile --target-os=darwin --arch=aarch64 --disable-asm --enable-pic \
               --host-cc=clang --extra-cflags='$(IPAD_FLAGS)' --extra-ldflags='$(IPAD_FLAGS)'
MVK_VER := 1.3.0
MVK_TAR := $(B)/MoltenVK-ios-$(MVK_VER).tar
MVK_URL := https://github.com/KhronosGroup/MoltenVK/releases/download/v$(MVK_VER)/MoltenVK-ios.tar
MVK_SHA256 := 8cff295513dea3ec754d3662070404d2db54b66f110d5fda1e51f9ed5023c9e1
MVK_DIR := $(O)/MoltenVK-$(MVK_VER)
MVK_LIB := $(MVK_DIR)/MoltenVK/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a
$(MVK_LIB): $(MVK_TAR)
	@mkdir -p $(MVK_DIR)
	tar -xf $< -C $(MVK_DIR) --strip-components=1
	test -s $@
	touch $@
LIB_STAMPS += $(MVK_LIB)
LIB_INC := -I$(SDL3_DIR)/include -I$(SHADERC_DIR)/include -I$(MVK_DIR)/MoltenVK/include
MACFLAGS := $(LIB_INC)
FRAMEWORKS := UIKit Metal QuartzCore Foundation CoreGraphics AudioToolbox CoreAudio GameController CoreHaptics \
              IOKit IOSurface CoreVideo CoreMedia AVFoundation CoreBluetooth CoreMotion OpenGLES UniformTypeIdentifiers
# SDL's UIKit backend looks up vkGetInstanceProcAddr by name.
LDFLAGS := -Wl,-dead_strip -Wl,-no_adhoc_codesign -Wl,-exported_symbol,_vkGetInstanceProcAddr \
           $(SDL_DEPS) $(MVK_LIB) $(SHADERC_DEPS) -lz $(addprefix -framework ,$(FRAMEWORKS))
.PHONY: ipad-deps ipad-code ipad-project
ipad-deps: $(LIB_STAMPS) $(AV_DEPS)
ipad-code: $(GEN_OBJ)
$(EXE): $(GEN_OBJ)

# gen runs in a separate invocation since GEN_SRC is resolved when make starts.
ifneq ($(words $(wildcard $(GEN)/main/main_table.c $(GEN)/sdk/sdk_table.c)),2)
ifneq ($(filter-out gen clean ipad-deps,$(or $(MAKECMDGOALS),all)),)
$(error Run make PLATFORM=ipad gen GAME="/path/to/data" first. See docs/IPAD.md)
endif
endif

# Xcode stores the user's signing team and bundle ID here. Leave these intact
# across rebuilds, including when the template in the repository changes.
IPAD_PROJECT := $(B)/MHXXRecomp.xcodeproj
$(IPAD_PROJECT)/project.pbxproj:
	@mkdir -p "$(@D)"
	cp ipad/project.pbxproj "$@"

ipad-project: $(EXE) $(IPAD_PROJECT)/project.pbxproj
	@echo "Open $(IPAD_PROJECT) in Xcode to sign and install on your iPad."

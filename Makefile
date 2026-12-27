# MHXX Recomp build (from MHGU Recomp's)
# Windows: MSYS2 UCRT64 (clang, lld, make; see docs/BUILD.md). Linux: clang (planned). macOS: Xcode's clang +
# make macos-deps (docs/MACOS.md).
#
#   make gen GAME=<folder with exefs/ and romfs/>   recompile the game code from your own dump into generated/
#   make -j4                                        build "build/MHXX Recomp.exe" (Linux: build/mhgurecomp) and the
#                                                   game code library, the launcher (build/mhxx-launcher.exe) and the
#                                                   texture extractor, with the DLLs and the game files (build/data):
#                                                   start build/mhxx-launcher.exe
# build/ holds only the game folder (what a player copies); the compiler's files go to obj/.
#   make PLATFORM=android ABI=arm64-v8a|x86_64      the Android APK instead (android/android.mk): build-android/
#   make PLATFORM=ipad                             local iPad executable + Xcode signing project (docs/IPAD.md)
UNAME := $(shell uname -s)
ifneq ($(filter MINGW% MSYS% CYGWIN% Windows_NT,$(UNAME) $(OS)),)
PLATFORM := windows
else ifeq ($(UNAME),Darwin)
PLATFORM := darwin
else
PLATFORM := linux
endif
# macOS: the SDK of the selected developer tools (xcode-select), as tools/build_gamecode.py does. Plain clang asks xcrun
# with no --sdk, which can name a newer Command Line Tools SDK than the selected Xcode's linker reads. Exported, so the
# libraries' builds and make_app.py use it too.
ifeq ($(PLATFORM),darwin)
export SDKROOT ?= $(shell /usr/bin/xcrun --sdk macosx --show-sdk-path)
# Apple Silicon only: on an Intel Mac (or a Terminal running under Rosetta) the game code would be built for x86 while
# tools/macos_deps.sh builds its libraries for arm64, and the link would fail far from the reason
ifneq ($(shell uname -m),arm64)
ifneq ($(MAKECMDGOALS),clean)
$(error macOS: Apple Silicon only (uname -m says $(shell uname -m)). On an Apple Silicon Mac, check that Terminal is not \
  set to open using Rosetta (Finder > Terminal > Get Info))
endif
endif
# a folder with a space in its path breaks the -I, -L and rpath arguments built from it
ifneq ($(word 2,$(CURDIR)),)
$(error macOS: the repository's folder has a space in its path ($(CURDIR)): move it to a folder without one)
endif
endif
# SHA-256 of standard input: sha256sum (macOS 14 and newer, Linux, MSYS2), or Perl's shasum (macOS 13 has only that)
SHA256SUM := $(if $(shell command -v sha256sum 2>/dev/null),sha256sum,shasum -a 256)
ANDROID  := $(filter android,$(PLATFORM))
ifeq ($(PLATFORM),ipad)
B        ?= build-ipad
O        ?= obj-ipad
GENARCH  ?=
endif
ABI      ?= arm64-v8a

GAME     ?= ../mhxx/game
GEN      ?= generated
B        ?= $(if $(ANDROID),build-android,build)
O        ?= $(if $(ANDROID),obj-android/$(ABI),obj)
CC       := clang
CXX      := clang++
ifeq ($(PLATFORM)-$(shell uname -m),darwin-arm64)
GENARCH  ?= -mcpu=apple-m1    # Apple Silicon
else
# AVX2 + FMA (Haswell or newer); Android: the ABI's baseline (arm64-v8a: ARMv8.0, x86_64: SSE4.2)
GENARCH  ?= $(if $(ANDROID),,-march=x86-64-v3)
endif
GENFLAGS := -O1 -fno-strict-aliasing -ffp-contract=off -fno-math-errno -Wno-return-type -Wno-unused-label \
            -Wno-parentheses-equality -Wno-unused-value -fvisibility=hidden -Iruntime $(GENARCH)

GEN_SRC  := $(strip $(wildcard $(GEN)/main/*.c) $(wildcard $(GEN)/sdk/*.c))
GEN_OBJ  := $(patsubst $(GEN)/%.c,$(O)/gen/%.o,$(GEN_SRC)) $(O)/gen/tools/gamelib_entry.o
RT_SRC   := $(wildcard runtime/*.c) $(wildcard runtime/hle/*.c) $(wildcard runtime/services/*.c) $(wildcard runtime/net/*.c) \
            runtime/nvn/objects.c runtime/nvn/cmdbuf.c runtime/nvn/nvn_args.c runtime/nvn/tegra.c runtime/nvn/formats.c \
            runtime/nvn/backend_null.c runtime/nvn/astc.c runtime/nvn/bcn.c runtime/nvn/textex.c runtime/nvn/maxwell/translate.c $(wildcard runtime/nvn/vulkan/*.c) \
            runtime/platform/$(PLATFORM).c
# (simd_int.c / neon.c, helpers of the recompiled code, live in the executable: the game code library imports them,
# and runtime/interp.c uses them too)
RT_HDRS  := $(wildcard runtime/*.h) $(wildcard runtime/hle/*.h) $(wildcard runtime/game/*.h) $(wildcard runtime/net/*.h) $(wildcard runtime/platform/*.h) $(wildcard runtime/nvn/*.h) $(wildcard runtime/nvn/*/*.h)

# FFmpeg (the game's movies, runtime/hle/movie.c): by default a small static build of a pinned FFmpeg release, made
# here from its source (downloaded once to third_party/ffmpeg/, checked against FFMPEG_SHA256) with only what the movies
# use: MP4 holding H.264 video and AAC audio. Nothing to install or ship (Linux distributions carry different FFmpeg
# versions, and an executable linked to one doesn't start with another), and no GPL parts: FFmpeg's LGPL 2.1 only.
# FFMPEG=system links the system's own avformat / avcodec / avutil instead.
# (macOS: the one tools/macos_deps.sh builds into $(DEPS), shipped in the app like SDL3 and shaderc)
ifeq ($(PLATFORM),darwin)
FFMPEG        ?= system
endif
FFMPEG        ?= bundled
FFMPEG_VER    := 9.0.2
FFMPEG_SHA256 := 8c3850283eb25fa026482078a04051e0be17347b09ef81a0849bec15a96e002e
FFMPEG_TAR    := third_party/ffmpeg/ffmpeg-$(FFMPEG_VER).tar.xz
FFMPEG_DIR    := $(O)/ffmpeg-$(FFMPEG_VER)
FFMPEG_LIBS   := $(addprefix $(FFMPEG_DIR)/lib/,libavformat.a libavcodec.a libavutil.a)
FFMPEG_CONF   := --disable-everything --disable-programs --disable-doc --disable-network --disable-autodetect \
                 --disable-debug --disable-avdevice --disable-avfilter --disable-swscale --disable-swresample \
                 --enable-static --disable-shared --enable-protocol=file --enable-demuxer=mov \
                 --enable-parser=h264,aac --enable-decoder=h264,aac
# (nasm: FFmpeg's assembly for x86; without it the plain C versions, fast enough for 960x540 movies)
FFMPEG_CONF   += $(if $(shell command -v nasm 2>/dev/null),,--disable-x86asm)
FFMPEG_CC      = $(CC)
ifeq ($(FFMPEG),system)
AV_LIBS  := -lavformat -lavcodec -lavutil
AV_DEPS  :=
else
AV_DEPS  := $(FFMPEG_LIBS)
AV_LIBS  :=
endif

# SDL3 and shaderc (Linux): by default static builds of pinned releases, made here from their sources like FFmpeg
# (downloaded once to third_party/, checked against their SHA-256), the versions MSYS2 has for the Windows build. Not
# every distribution has them (Ubuntu 24.04 / Linux Mint 22: no SDL3), and a distribution's own can need a newer glibc
# than GLIBC_MAX. SDL still loads X11, Wayland, libdecor, PipeWire / PulseAudio / ALSA, udev... from the system when
# it runs, as its shared library does. Needs cmake. SDL3=system / SHADERC=system link the system's libSDL3.so.0 /
# libshaderc_shared.so.1 instead. (Windows: always MSYS2's, their DLLs bundled. macOS: the libraries
# tools/macos_deps.sh builds into $(DEPS), shipped in the app.)
SDL3          ?= $(if $(filter windows darwin,$(PLATFORM)),system,bundled)
SHADERC       ?= $(if $(filter windows darwin,$(PLATFORM)),system,bundled)
SDL3_VER      := 3.4.18
SDL3_SHA256   := 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
SDL3_TAR      := third_party/sdl3/SDL3-$(SDL3_VER).tar.gz
SDL3_DIR      := $(O)/sdl3-$(SDL3_VER)
SDL3_CONF     := -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF
# (what a player's desktop needs: the configure must find these, or SDL would quietly build without them)
SDL3_NEED     := X11 WAYLAND WAYLAND_LIBDECOR PIPEWIRE PULSEAUDIO ALSA HIDAPI LIBUDEV DBUS
# shaderc with the glslang and SPIRV-Tools / SPIRV-Headers releases it was released with, in one static library
SHADERC_VER   := 2026.4
GLSLANG_VER   := 16.6.0
SPIRV_VER     := 1.4.363.0
SHADERC_PARTS := shaderc-$(SHADERC_VER) glslang-$(GLSLANG_VER) SPIRV-Tools-$(SPIRV_VER) SPIRV-Headers-$(SPIRV_VER)
SHADERC_TARS  := $(patsubst %,third_party/shaderc/%.tar.gz,$(SHADERC_PARTS))
SHADERC_DIR   := $(O)/shaderc-$(SHADERC_VER)
SHADERC_CONF  := -DSHADERC_SKIP_TESTS=ON -DSHADERC_SKIP_EXAMPLES=ON -DSHADERC_SKIP_COPYRIGHT_CHECK=ON \
                 -DSPIRV_SKIP_EXECUTABLES=ON -DSPIRV_SKIP_TESTS=ON -DSPIRV_WERROR=OFF -DSPIRV_TOOLS_BUILD_STATIC=ON \
                 -DENABLE_GLSLANG_BINARIES=OFF -DGLSLANG_TESTS=OFF
# (MAKEFLAGS=: cmake's own make runs on its own, not in this one's jobs)
CMAKE_BUILD   = cd $(1) && MAKEFLAGS= cmake -S src -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=$(CC) \
                    -DCMAKE_CXX_COMPILER=$(CXX) -DCMAKE_POSITION_INDEPENDENT_CODE=ON $(2) > configure.log 2>&1 \
                    || { tail -20 configure.log; exit 1; }; \
                MAKEFLAGS= cmake --build build --parallel $$(nproc) $(3) > build.log 2>&1 || { tail -30 build.log; exit 1; }
ifeq ($(SDL3),system)
SDL_DEPS :=
SDL_LIBS := -lSDL3
else
SDL_DEPS := $(SDL3_DIR)/lib/libSDL3.a
SDL_LIBS := $(SDL_DEPS) -pthread -lm
endif
ifeq ($(SHADERC),system)
SHADERC_DEPS :=
SHADERC_LIBS := -lshaderc_shared
else
SHADERC_DEPS := $(SHADERC_DIR)/lib/libshaderc_combined.a
SHADERC_LIBS := $(SHADERC_DEPS)
endif
# the libraries' headers, for everything compiled here (the stamps: built before anything includes them)
LIB_INC    := $(if $(SDL_DEPS),-I$(SDL3_DIR)/include -DMHGU_SDL_BUNDLED) $(if $(SHADERC_DEPS),-I$(SHADERC_DIR)/include)
LIB_STAMPS := $(if $(SDL_DEPS),$(SDL3_DIR)/.built) $(if $(SHADERC_DEPS),$(SHADERC_DIR)/.built)

ifeq ($(PLATFORM),windows)
# (its name has a space: escaped here for make, quoted in the recipes that use $@)
EXE      := $(B)/MHXX\ Recomp.exe
OSFLAGS  := -D_FILE_OFFSET_BITS=64 -DWIN32_LEAN_AND_MEAN -DNOMINMAX -D_CRT_RAND_S -D_POSIX_THREAD_SAFE_FUNCTIONS
GENFLAGS += -D_FILE_OFFSET_BITS=64
# (the GCC runtime - libstdc++, libgcc, winpthreads - linked in: three DLLs fewer to ship, and their licenses ask no
# more than their notices then; build/licenses has those)
# Opus (voice chat, runtime/voice.c; pacman -S mingw-w64-ucrt-x86_64-opus): linked in. Without it the game builds with
# voice chat off (voice.c: __has_include).
OPUS_LIBS :=
ifneq ($(shell pkg-config --exists opus 2>/dev/null && echo y),)
OPUS_LIBS := -Wl,-Bstatic -lopus -Wl,-Bdynamic
endif
LDFLAGS  := -fuse-ld=lld -Wl,--stack,268435456 $(SDL_LIBS) $(AV_LIBS) $(OPUS_LIBS) -lvulkan-1 $(SHADERC_LIBS) -lwinmm -lversion -lole32 -lshell32 -luuid -lws2_32 \
            -lbcrypt -lwinhttp -static-libgcc -static-libstdc++ -Wl,-Bstatic -lwinpthread -lz -Wl,-Bdynamic \
            -Wl,--export-all-symbols -Wl,--out-implib,$(O)/mhgurecomp.dll.a
GAMELIB  := $(B)/mhgugame.dll
GAMELIB_LDFLAGS := -shared -fuse-ld=lld -static-libgcc $(O)/mhgurecomp.dll.a
# the game's icon (extras/icon/mhgurecomp.rc; the launcher's: tools/launcher/icon); llvm-windres comes with MSYS2's
# llvm-tools, which not every setup has: binutils' windres makes it too
WINDRES  ?= $(if $(shell command -v llvm-windres 2>/dev/null),llvm-windres,windres)
ICON_RES := $(O)/icon.res.o
else ifeq ($(PLATFORM),android)
include android/android.mk
else ifeq ($(PLATFORM),ipad)
include ipad/ipad.mk
else ifeq ($(PLATFORM),darwin)
# Built for macOS $(MACOS_MIN) and newer, against SDL3, FFmpeg, shaderc and the Vulkan loader that tools/macos_deps.sh
# built for it in $(DEPS) (make macos-deps; Homebrew's load only on the macOS they were installed on). From Homebrew:
# vulkan-headers and molten-vk (docs/MACOS.md); VMA in third_party/vk_mem_alloc
BREW     ?= $(shell brew --prefix 2>/dev/null || echo /opt/homebrew)
DEPS     ?= third_party/macos-deps
MACOS_MIN ?= 13.0
ifeq ($(wildcard $(DEPS)/lib/libSDL3.dylib),)
ifeq ($(filter macos-deps gen clean test-lift test-settings-locale test-macos-save test-cloud,$(MAKECMDGOALS)),)
$(error no libraries in $(DEPS): make macos-deps first (docs/MACOS.md))
endif
endif
EXE      := $(B)/mhgurecomp
MINFLAG  := -mmacosx-version-min=$(MACOS_MIN)
OSFLAGS  := -I$(DEPS)/include -I$(BREW)/opt/vulkan-headers/include $(MINFLAG)
GENFLAGS += -fPIC $(MINFLAG)
# (the rpath: build/mhgurecomp runs from there; make_app replaces it with the app's Frameworks folder)
# Opus (voice chat, runtime/voice.c): tools/macos_deps.sh's static libopus, linked in. Libraries built before it was
# added have none: the game then builds with voice chat off (make macos-deps builds just Opus)
OPUS_LIBS := $(wildcard $(DEPS)/lib/libopus.a)
# (Opus added to an old build by make macos-deps: voice.c, built with voice chat off, is compiled again)
$(O)/rt/voice.o: $(wildcard $(DEPS)/.opus)
LDFLAGS  := -L$(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS)/lib) $(MINFLAG) -rdynamic -lSDL3 $(AV_LIBS) $(OPUS_LIBS) \
            -lvulkan -lshaderc_shared -lz -lpthread -lm -framework Cocoa -framework Metal
# (the Settings menu; building the game code on a player's Mac)
RT_OBJC  := runtime/platform/darwin_menu.m runtime/platform/darwin_gamecode.m runtime/cloud/cloud.m runtime/cloud/drive.m runtime/cloud/history.m
RT_SRC   += runtime/platform/darwin_save.c
GAMELIB  := $(B)/mhgugame.dylib
# (a Mach-O bundle: the game code's imports of runtime functions resolve against the executable at link time)
GAMELIB_LDFLAGS := -bundle -bundle_loader $(EXE) $(MINFLAG)
# (make test-settings / test-engine-modules: SDL from $(DEPS))
TEST_LDFLAGS := -L$(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS)/lib)
# (what the C++ and third-party objects compiled outside RTFLAGS need here: the headers above, the same macOS)
MACFLAGS := $(OSFLAGS)
# (Apple's clang++ starts at an older C++ than MSYS2's and Linux's: the overlay and settings panel use C++17)
MACCXX   := -std=gnu++17
else
EXE      := $(B)/mhgurecomp
OSFLAGS  :=
GENFLAGS += -fPIC
RT_SRC   += runtime/platform/linux_glibc.c $(if $(SDL_DEPS),runtime/platform/linux_sdl.c)
FFMPEG_CONF += --enable-pic
# (--exclude-libs: the static libraries linked in - SDL3, shaderc with glslang, FFmpeg - stay inside; only the runtime's
# own functions are exported, for the game code library. A Vulkan layer or overlay with its own glslang or SDL then
# doesn't bind to ours, as happened with ImGui: see IMGUIFLAGS.)
OPUS_LIBS := $(if $(shell pkg-config --exists opus 2>/dev/null && echo y),-lopus)  # (voice chat: libopus-dev)
LDFLAGS  := -fuse-ld=lld -rdynamic -Wl,--exclude-libs,ALL $(SDL_LIBS) $(AV_LIBS) $(OPUS_LIBS) -lvulkan $(SHADERC_LIBS) -lpthread -ldl -lm -lz
# The programs start with glibc GLIBC_MAX or later (Ubuntu 24.04, Linux Mint 22, Debian 13, SteamOS): calls to the
# functions newer glibc versions gave a new symbol version go to the old one (runtime/platform/linux_glibc.c), and the
# link checks that nothing newer is left.
GLIBC_MAX  := 2.39
GLIBC_WRAP := sqrtf acosf asinf atan2f log10f sinh cosh
GLIBC_WRAP_FLAGS := $(foreach f,$(GLIBC_WRAP),-Wl,--wrap=$(f))
LDFLAGS  += $(GLIBC_WRAP_FLAGS)
GAMELIB  := $(B)/mhgugame.so
GAMELIB_LDFLAGS := -shared -fuse-ld=lld
endif

# GAMELIB_ID: what the game code library is compiled against. A library with another id is refused at startup.
GAMELIB_SRCS := tools/gen.py tools/lifter.py tools/neon.py tools/nso.py tools/gamelib_entry.c \
                runtime/hle/hle_symbols.txt runtime/cpu.h runtime/vfp.h runtime/neon_rt.h runtime/gamelib.h
GAMELIB_ID := $(shell (cat $(GAMELIB_SRCS); echo '$(GENFLAGS)') | $(SHA256SUM) | cut -c1-16)
# SHADER_ID: the shader translator, whose output cache/programs.bin keeps (runtime/nvn/vulkan/exec.c): the cache stays
# valid across builds until the translator changes. (Line endings ignored: the same sources hash the same everywhere.)
SHADER_SRCS := runtime/nvn/maxwell/translate.c runtime/nvn/maxwell/shader.h
SHADER_ID := $(shell cat $(SHADER_SRCS) | tr -d '\r' | $(SHA256SUM) | cut -c1-16)
# VERSION: this build's release (git describe: 0.10.3 on a release's tag, 0.10.3-4-gabc1234 after it), in the log and
# the release's version.txt (tools/dist.py; the launcher's update compares it with GitHub's). make dist VERSION=0.10.4 for a
# release built before its tag is made.
VERSION ?= $(shell git describe --tags 2>/dev/null || echo unknown)

RT_OBJ   = $(patsubst runtime/%.c,$(O)/rt/%.o,$(RT_SRC)) $(patsubst runtime/%.m,$(O)/rt/%.o,$(RT_OBJC)) $(RT_CXX) $(O)/rt/overlay.o $(O)/rt/settings_panel.o $(IMGUI_OBJ) \
           $(O)/updater/sha256.o $(if $(filter ipad,$(PLATFORM)),,$(O)/updater/http.o $(O)/updater/json.o) $(ICON_RES) $(RNNOISE_OBJ)
# RNNoise 0.1.1 (third_party/rnnoise, BSD): voice chat's noise suppression (runtime/voice.c)
RNNOISE_SRC := $(addprefix third_party/rnnoise/src/,denoise.c rnn.c rnn_data.c pitch.c kiss_fft.c celt_lpc.c)
RNNOISE_OBJ := $(patsubst third_party/rnnoise/src/%.c,$(O)/rnnoise/%.o,$(RNNOISE_SRC))
# (updater/sha256.c: runtime/net/ldn.c hashes the matchmaking key with it)
# Dear ImGui with cimgui's C API (third_party/cimgui: Forge plugins' ImGui, runtime/forge_imgui.c, overlay.cpp)
IMGUI    := third_party/cimgui
IMGUI_SRC := $(IMGUI)/cimgui.cpp $(addprefix $(IMGUI)/imgui/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp imgui_demo.cpp)
IMGUI_SRC += $(if $(filter 1,$(NULL_GPU)),,$(IMGUI)/imgui/backends/imgui_impl_vulkan.cpp)
IMGUI_OBJ := $(patsubst $(IMGUI)/%.cpp,$(O)/imgui/%.o,$(IMGUI_SRC))
# (-fvisibility=hidden: without it the executable exports Dear ImGui's C++ symbols, and an overlay that links the
# system ImGui (MangoHud -> libimgui.so.1) binds its HUD's calls into ours: its 1.91 ImFontAtlas handed to our 1.92
# code crashes at swap-chain creation. Our own code and the Forge plugins' ImGui thunks bind inside the executable.)
# (debug info records the build folder unless told otherwise: -fdebug-compilation-dir keeps it out of the release)
NOPATH   := -fdebug-compilation-dir=.
IMGUIFLAGS := -O2 -g $(NOPATH) -fvisibility=hidden -DCIMGUI_NO_EXPORT -I$(IMGUI) -I$(IMGUI)/imgui $(LIB_INC) $(MACFLAGS) $(MACCXX)
# (vendored VulkanMemoryAllocator fallback: -I on a missing dir is ignored, so MSYS2 builds
# with the system vulkan-memory-allocator package are unaffected)
RTFLAGS  := -O2 -g $(NOPATH) -fno-strict-aliasing -Wall -Wno-unused-function -Iruntime -Ithird_party/vk_mem_alloc -I$(IMGUI) $(OSFLAGS) $(LIB_INC)
RTFLAGS  += -Ithird_party/rnnoise/include -DHAVE_RNNOISE
# FSR 3.1 temporal upscaler (runtime/nvn/vulkan/fsr.c): third_party/fsr-vulkan = AMD FidelityFX SDK 1.1.4's FSR 3.1.4
# upscaler (host scheduler, Vulkan backend, its GLSL) + a portable C wrapper, all MIT. No AMD binaries: the shaders are
# compiled with shaderc from the embedded GLSL when first used (src/ffx_fsr3_shaderblobs.cpp), linked into the executable.
FSR      := third_party/fsr-vulkan
FFX      := $(FSR)/upstream/ffx-1.1.4/sdk
FSR_SRC  := $(FSR)/src/ffx_vk_portable.c $(FSR)/src/ffx_vk_fsr3_portable.cpp $(FSR)/src/ffx_fsr3_shaderblobs.cpp \
            $(FSR)/src/ffx_fsr3_glsl.c \
            $(addprefix $(FFX)/src/,shared/ffx_assert.cpp shared/ffx_message.cpp shared/ffx_object_management.cpp \
              shared/ffx_breadcrumbs_list.cpp components/fsr3upscaler/ffx_fsr3upscaler.cpp backends/vk/ffx_vk.cpp \
              backends/shared/ffx_shader_blobs.cpp)
FSR_OBJ  := $(patsubst $(FSR)/%,$(O)/fsr/%.o,$(FSR_SRC))
FSRFLAGS := -O2 -w $(NOPATH) -DFFX_VK_PORTABLE_HAS_FSR3_UPSCALER=1 -DFFX_FSR3UPSCALER=1 -DDISABLE_FFX_DEBUG_BREAK=1 $(OSFLAGS) $(LIB_INC) \
            -I$(FSR)/include -I$(FFX)/include -I$(FFX)/src/shared -I$(FFX)/src/components -I$(FFX)/src/backends/shared \
            -I$(FFX)/src/backends/shared/blob_accessors
# the GLSL embedded by ffx_fsr3_glsl.c (assembler .incbin, paths relative to the directory make runs in)
FFX_GPU  := $(FFX)/include/FidelityFX/gpu
FFX_PASS := $(FFX)/src/backends/vk/shaders/fsr3upscaler
$(O)/fsr/src/ffx_fsr3_glsl.c.o: FSRFLAGS += -DFFX_GPU_DIR='"$(FFX_GPU)"' -DFFX_PASS_DIR='"$(FFX_PASS)"'
$(O)/fsr/src/ffx_fsr3_glsl.c.o: $(wildcard $(FFX_GPU)/*.h $(FFX_GPU)/*/*.h $(FFX_PASS)/*.glsl)
RTFLAGS  += -I$(FSR)/include
.DEFAULT_GOAL := all
# NULL_GPU=1: no renderer (runtime/nvn/backend_null.c: the game runs, nothing is drawn)
ifeq ($(NULL_GPU),1)
RTFLAGS  += -DMHGU_NULL_BACKEND
RT_SRC   := $(filter-out runtime/nvn/vulkan/%,$(RT_SRC))
RT_CXX   :=
else
RT_CXX   := $(O)/rt/nvn/vulkan/vma.o $(FSR_OBJ)
endif

ifeq ($(PLATFORM),ipad)
all: ipad-project
else
all: $(EXE) $(if $(GEN_SRC),$(GAMELIB)) $(if $(filter windows,$(PLATFORM)),bundle) \
     $(if $(ANDROID),apk,data licenses pipelist $(if $(filter darwin,$(PLATFORM)),,launcher texextract))
endif

ifeq ($(PLATFORM),darwin)
# Synthetic guest RAM and local files only. No device, game installation or iCloud access.
GAMEPLAY_TEST_SRC := $(addprefix runtime/hle/,$(addsuffix .c,atkstep shellstep pushstep emjump emturn plcarry ballista \
                     hunt_controls input mousecam walkcycle))
.PHONY: test-gameplay
test-gameplay: tests/test_gameplay.c runtime/pause.c $(GAMEPLAY_TEST_SRC)
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) -include tests/gameplay_ram.h -Wl,-dead_strip $^ -o $(O)/settings-test/test-gameplay
	$(O)/settings-test/test-gameplay

.PHONY: test-runtime-stability
test-runtime-stability: $(O)/rt/nvn/vulkan/textures.o $(O)/rt/platform/darwin.o
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) -Wl,-dead_strip tests/test_runtime_stability.c $^ $(TEST_LDFLAGS) $(AV_LIBS) -o $(O)/settings-test/test-runtime-stability
	$(O)/settings-test/test-runtime-stability
	$(CC) $(RTFLAGS) -Wl,-dead_strip tests/test_save_guard.c -o $(O)/settings-test/test-save-guard
	$(O)/settings-test/test-save-guard

# Exercise the version frames without opening a LAN socket or contacting the hub.
.PHONY: test-ldn-compat
test-ldn-compat:
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) -Wl,-dead_strip tests/test_ldn_compat.c -o $(O)/settings-test/test-ldn-compat
	$(O)/settings-test/test-ldn-compat

.PHONY: test-ipad-voice
test-ipad-voice: $(RNNOISE_OBJ)
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) -DMHXX_IPAD tests/test_ipad_voice.c $^ $(TEST_LDFLAGS) $(SDL_LIBS) $(OPUS_LIBS) -o $(O)/settings-test/test-ipad-voice
	$(O)/settings-test/test-ipad-voice

.PHONY: test-compendium
test-compendium:
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) tests/test_compendium.c -o $(O)/settings-test/test-compendium
	$(O)/settings-test/test-compendium

# Exercise the real ImGui foreground list without a window or GPU.
.PHONY: test-mapassist
test-mapassist: $(filter-out %/imgui_demo.o %/imgui_impl_vulkan.o,$(IMGUI_OBJ))
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) -include tests/gameplay_ram.h -c runtime/mapassist.c -o $(O)/settings-test/map-runtime.o
	$(CC) $(RTFLAGS) -DCIMGUI_NO_EXPORT -c tests/test_mapassist.c -o $(O)/settings-test/mapassist.o
	$(CXX) $(MINFLAG) -Wl,-dead_strip $(O)/settings-test/mapassist.o $(O)/settings-test/map-runtime.o $^ $(TEST_LDFLAGS) $(SDL_LIBS) -o $(O)/settings-test/test-mapassist
	$(O)/settings-test/test-mapassist

# Discard unrelated loader and interpreter code so the test needs no game files.
.PHONY: test-mod-padding
test-mod-padding:
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) tests/test_mod_padding.c runtime/interp.c -Wl,-dead_strip -o $(O)/settings-test/test-mod-padding
	$(O)/settings-test/test-mod-padding

.PHONY: test-solo-balance
test-solo-balance:
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) tests/test_solo_balance.c runtime/hle/solo_balance.c runtime/arcmerge.c -Wl,-dead_strip -lz -o $(O)/settings-test/test-solo-balance
	@cd $(O)/settings-test && tmp=$$(mktemp -d solo.XXXXXX) && \
	    trap 'rm -rf "$$tmp"' EXIT && (cd "$$tmp" && ../test-solo-balance auto && \
	    printf '0 0 0.6\n10101 0 0.5\n10101 7 0.4\n' > solo_balance.tsv && ../test-solo-balance custom && \
	    echo '10101 7 0.3' >> solo_balance.tsv && ../test-solo-balance invalid)
	@echo "test-solo-balance: OK"

.PHONY: test-ipad-power
test-ipad-power:
	@mkdir -p $(O)/settings-test
	$(CC) -O2 -Wall -Wextra $(OSFLAGS) -Wl,-dead_strip -fobjc-arc -DMHXX_IPAD -framework Foundation -Iruntime tests/test_ipad_power.m runtime/nvn/nvn_args.c runtime/config.c runtime/platform/darwin.c -o $(O)/settings-test/test-ipad-power
	$(O)/settings-test/test-ipad-power

.PHONY: test-ipad-pause
test-ipad-pause:
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) -DMHXX_IPAD tests/test_ipad_pause.c runtime/pause.c -o $(O)/settings-test/test-ipad-pause
	$(O)/settings-test/test-ipad-pause

.PHONY: test-ipad-touch
test-ipad-touch:
	@mkdir -p $(O)/settings-test
	$(CC) -Wall -Wextra $(OSFLAGS) -Iruntime tests/test_ipad_touch.c -o $(O)/settings-test/test-ipad-touch
	$(O)/settings-test/test-ipad-touch

.PHONY: test-cloud
test-cloud:
	@mkdir -p $(O)/settings-test
	$(CC) -Wall -Wextra $(MINFLAG) -fobjc-arc -framework Foundation -lz -Iruntime tests/test_cloud.m runtime/cloud/history.m runtime/cloud/drive.m -o $(O)/settings-test/test-cloud
	$(O)/settings-test/test-cloud

.PHONY: test-cloud-runtime
test-cloud-runtime:
	@mkdir -p $(O)/settings-test
	$(CC) -Wall -Wextra $(OSFLAGS) -fobjc-arc -framework Foundation -lz -Iruntime tests/test_cloud_runtime.m runtime/cloud/history.m runtime/cloud/drive.m -L$(DEPS)/lib -Wl,-rpath,$(abspath $(DEPS)/lib) -lSDL3 -o $(O)/settings-test/test-cloud-runtime
	$(O)/settings-test/test-cloud-runtime

.PHONY: test-macos-save
test-macos-save:
	@mkdir -p $(O)/settings-test
	$(CC) -Wall $(MINFLAG) -Iruntime tests/test_macos_save.c runtime/platform/darwin_save.c -o $(O)/settings-test/test-macos-save
	@cd $(O)/settings-test && tmp=$$(mktemp -d save.XXXXXX) && \
	    trap 'rm -rf "$$tmp"' EXIT && (cd "$$tmp" && ../test-macos-save)
endif

# Host-only INI/settings regression test: no game dump or generated code required.
.PHONY: test-settings
test-settings: $(LIB_STAMPS)
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) tests/test_settings.c runtime/config.c runtime/log.c runtime/config_store.c $(TEST_LDFLAGS) $(SDL_LIBS) -lm -o $(O)/settings-test/test-settings$(if $(filter windows,$(PLATFORM)),.exe)
	$(O)/settings-test/test-settings$(if $(filter windows,$(PLATFORM)),.exe) $(O)/settings-test/settings.ini

# Engine modules (docs/ENGINE-MODULES.md). example-engine-module builds the example into the folder layout engine_modules/
# expects; test-engine-modules builds the loader (runtime/engine_module.c) into a host program and checks it against test
# modules - one that loads, and the ways one can fail - without the game files.
ENGMOD_EXT  := $(if $(filter windows,$(PLATFORM)),dll,$(if $(filter darwin,$(PLATFORM)),dylib,so))
ENGMOD_CC   := $(CC) -O2 -Wall -fPIC -shared $(if $(filter darwin,$(PLATFORM)),$(MINFLAG),-fuse-ld=lld)
ENGMOD_TEST := $(O)/engine-module-test
ENGMOD_SRC  := extras/example-engine-module/example_engine_module.c
.PHONY: example-engine-module test-engine-modules
example-engine-module:
	@mkdir -p $(ENGMOD_TEST)/engine_modules/example
	$(ENGMOD_CC) $(ENGMOD_SRC) -o $(ENGMOD_TEST)/engine_modules/example/example.$(ENGMOD_EXT)
	@echo "built $(ENGMOD_TEST)/engine_modules/example: copy the folder to engine_modules/ and add the line 'example' to engine_modules/enabled.txt"

test-engine-modules: $(LIB_STAMPS)
	@rm -rf $(ENGMOD_TEST)/t && mkdir -p $(ENGMOD_TEST)/t/good $(ENGMOD_TEST)/t/hidden $(ENGMOD_TEST)/t/badapi $(ENGMOD_TEST)/t/noapi $(ENGMOD_TEST)/t/declines $(ENGMOD_TEST)/t/notamodule
	$(ENGMOD_CC) $(ENGMOD_SRC) -o $(ENGMOD_TEST)/t/good/good.$(ENGMOD_EXT)
	cp $(ENGMOD_TEST)/t/good/good.$(ENGMOD_EXT) $(ENGMOD_TEST)/t/hidden/hidden.$(ENGMOD_EXT)
	$(ENGMOD_CC) -DEXAMPLE_API=99 $(ENGMOD_SRC) -o $(ENGMOD_TEST)/t/badapi/badapi.$(ENGMOD_EXT)
	$(ENGMOD_CC) -DEXAMPLE_NO_API $(ENGMOD_SRC) -o $(ENGMOD_TEST)/t/noapi/noapi.$(ENGMOD_EXT)
	$(ENGMOD_CC) -DEXAMPLE_DECLINE $(ENGMOD_SRC) -o $(ENGMOD_TEST)/t/declines/declines.$(ENGMOD_EXT)
	printf 'int unrelated;\n' > $(ENGMOD_TEST)/t/notamodule.c
	$(ENGMOD_CC) $(ENGMOD_TEST)/t/notamodule.c -o $(ENGMOD_TEST)/t/notamodule/notamodule.$(ENGMOD_EXT)
	printf '\357\273\277good\n# the loader test\n  badapi  \nnoapi\ndeclines\nnotamodule\nnosuch\n../evil\ngood\n' > $(ENGMOD_TEST)/t/enabled.txt
	$(CC) $(RTFLAGS) tests/test_engine_module.c runtime/engine_module.c runtime/config.c runtime/log.c runtime/config_store.c $(TEST_LDFLAGS) $(SDL_LIBS) -lm -o $(ENGMOD_TEST)/test-engine-module$(if $(filter windows,$(PLATFORM)),.exe)
	MHGU_ENGINE_MODULES_DIR=$(ENGMOD_TEST)/t $(ENGMOD_TEST)/test-engine-module$(if $(filter windows,$(PLATFORM)),.exe) > $(ENGMOD_TEST)/t/out.txt 2>&1 || { cat $(ENGMOD_TEST)/t/out.txt; exit 1; }
	@cat $(ENGMOD_TEST)/t/out.txt
	@for want in 'good: starting' 'good: loaded (Example' '\[example\] port test-version' 'badapi: built for engine module API 99' \
	             'noapi: no mhgu_engine_module_api' 'declines: the module declined' 'notamodule: no mhgu_engine_module_api' \
	             'nosuch: no such folder' '"../evil" is not a folder name' 'engine modules loaded .*: Example' '\[example\] shutdown'; do \
	    grep -q "$$want" $(ENGMOD_TEST)/t/out.txt || { echo "missing in the log: $$want"; exit 1; }; done
	@! grep -q 'hidden' $(ENGMOD_TEST)/t/out.txt || { echo "a module enabled.txt does not list was loaded"; exit 1; }
	@! grep -Eq 'folder .*/(badapi|noapi)' $(ENGMOD_TEST)/t/out.txt || { echo "the entry of a refused module was called"; exit 1; }
	@test "$$(grep -c 'good: loaded' $(ENGMOD_TEST)/t/out.txt)" = 1 || { echo "good loaded twice"; exit 1; }
	@echo "test-engine-modules: OK"

# Host-only test of the cheats folder being read again: no game dump or generated code required.
.PHONY: test-cheats
test-cheats: $(LIB_STAMPS)
	@mkdir -p $(O)/settings-test
	$(CC) $(RTFLAGS) tests/test_cheats.c runtime/cheats.c runtime/log.c $(TEST_LDFLAGS) $(SDL_LIBS) -lpthread -o $(O)/settings-test/test-cheats$(if $(filter windows,$(PLATFORM)),.exe)
	cd $(O)/settings-test && ./test-cheats$(if $(filter windows,$(PLATFORM)),.exe)

$(O)/gen/%.o: $(GEN)/%.c runtime/cpu.h runtime/vfp.h runtime/neon_rt.h
	@mkdir -p $(dir $@)
	@$(CC) $(GENFLAGS) -c $< -o $@


# the id as a file, rewritten only when it changes: both sides of the library interface rebuild together
$(O)/gamelib.id: FORCE
	@mkdir -p $(O); [ "$$(cat $@ 2>/dev/null)" = '$(GAMELIB_ID)' ] || echo '$(GAMELIB_ID)' > $@

$(O)/gen/tools/gamelib_entry.o: tools/gamelib_entry.c $(O)/gamelib.id
	@mkdir -p $(dir $@)
	$(CC) $(GENFLAGS) -DGAMELIB_ID='"$(GAMELIB_ID)"' -c $< -o $@
$(O)/rt/gamelib.o: $(O)/gamelib.id
$(O)/rt/gamelib.o: RTFLAGS += -DGAMELIB_ID='"$(GAMELIB_ID)"'
$(O)/shader.id: FORCE
	@mkdir -p $(O); [ "$$(cat $@ 2>/dev/null)" = '$(SHADER_ID)' ] || echo '$(SHADER_ID)' > $@
$(O)/rt/nvn/vulkan/exec.o: $(O)/shader.id
$(O)/rt/nvn/vulkan/exec.o: RTFLAGS += -DSHADER_ID='"$(SHADER_ID)"'
$(O)/version.id: FORCE
	@mkdir -p $(O); [ "$$(cat $@ 2>/dev/null)" = '$(VERSION)' ] || echo '$(VERSION)' > $@
$(O)/rt/ui.o: extras/icon/mhgurecomp-128.png
# (the font the Korean patch's Hangul is drawn again from, built in: .incbin, the path relative to the repository)
$(O)/rt/nvn/vulkan/hangulfont.o: third_party/paperlogy/Paperlogy-5Medium.ttf runtime/nvn/vulkan/hangulfont_ks.h
# (MHGU's fingerprints for GU data mods, built in: tools/gumanifest)
$(O)/rt/gumods.o: extras/gu140.idx
$(O)/rt/main.o: $(O)/version.id
$(O)/rt/main.o: RTFLAGS += -DMHGU_VERSION='"$(VERSION)"'

$(O)/rt/services/audio.o: runtime/services/ipad_effects.h
$(O)/rt/%.o: runtime/%.c $(RT_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(RTFLAGS) -c $< -o $@

$(O)/rt/cloud/%.o: runtime/cloud/%.m $(wildcard runtime/cloud/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(RTFLAGS) -fobjc-arc -c $< -o $@

$(O)/rt/%.o: runtime/%.m $(RT_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(RTFLAGS) -fobjc-arc -c $< -o $@

$(O)/rt/forge_imgui.o: runtime/forge_imgui_thunks.inc $(IMGUI)/cimgui.h
$(O)/rt/forge_imgui.o: RTFLAGS += -DCIMGUI_NO_EXPORT -Wno-unused-variable

$(O)/rt/overlay.o: runtime/overlay.cpp runtime/overlay.h runtime/forge.h
	@mkdir -p $(dir $@)
	$(CXX) $(IMGUIFLAGS) $(if $(filter 1,$(NULL_GPU)),-DMHGU_NULL_BACKEND) -Wall -Iruntime -c $< -o $@

$(O)/rt/settings_panel.o: runtime/settings_panel.cpp runtime/settings_panel.h runtime/modorder.h runtime/config.h runtime/settings_locale.h runtime/settings_icons.h runtime/app_actions.h runtime/overlay.h runtime/net/net.h
	@mkdir -p $(dir $@)
	$(CXX) $(IMGUIFLAGS) -Wall -Iruntime -c $< -o $@

$(O)/rnnoise/%.o: third_party/rnnoise/src/%.c
	@mkdir -p $(dir $@)
	$(CC) -O2 -w $(NOPATH) -Ithird_party/rnnoise/include $(MACFLAGS) -c $< -o $@

$(O)/imgui/%.o: $(IMGUI)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(IMGUIFLAGS) -w -c $< -o $@

$(O)/rt/nvn/vulkan/vma.o: runtime/nvn/vulkan/vma.cpp
	@mkdir -p $(dir $@)
	$(CXX) -O2 -w $(NOPATH) -Ithird_party/vk_mem_alloc $(MACFLAGS) $(MACCXX) -c $< -o $@

$(O)/fsr/%.c.o: $(FSR)/%.c
	@mkdir -p $(dir $@)
	$(CC) -std=c11 $(FSRFLAGS) -c $< -o $@

$(O)/fsr/%.cpp.o: $(FSR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) -std=c++17 $(FSRFLAGS) -include $(FSR)/src/$(if $(filter windows,$(PLATFORM)),ffx_mingw_portability.hpp,ffx_1_1_4_portability.hpp) -c $< -o $@

$(EXE): $(RT_OBJ) $(AV_DEPS)
	@mkdir -p $(B)
	$(CXX) -o "$@" $^ $(LDFLAGS)
	$(GLIBC_CHECK)

# The update's pieces (updater/: HTTPS, SHA-256, archives, the release's JSON) are the launcher's
# (tools/launcher/update.cpp; MHGU Recomp's separate updater program is gone); the game uses updater/sha256.c.
$(O)/updater/%.o: updater/%.c updater/updater.h $(O)/version.id
	@mkdir -p $(dir $@)
	$(CC) -O2 -g $(NOPATH) -Wall $(OSFLAGS) $(LIB_INC) -DMHGU_VERSION='"$(VERSION)"' -c $< -o $@
# (SDL3 / shaderc: their headers before anything is compiled, their archives in LDFLAGS)
$(RT_OBJ): $(LIB_STAMPS)
$(ICON_RES): extras/icon/mhgurecomp.rc extras/icon/mhgurecomp.ico
	@mkdir -p $(dir $@)
	$(WINDRES) -I extras/icon -O coff -o $@ $<

# (Linux: a program starts with glibc GLIBC_MAX and libstdc++ GLIBCXX_MAX or later, see LDFLAGS; this checks the one
# just linked. GLIBCXX_MAX: GCC 13's, the oldest of those distributions.)
GLIBCXX_MAX := 3.4.32
ifeq ($(PLATFORM),linux)
define GLIBC_CHECK
@new=$$(objdump -T $@ | awk -v max=$(GLIBC_MAX) -v cxx=$(GLIBCXX_MAX) ' \
	  match($$0, /GLIBC_[0-9.]+/) { split(substr($$0, RSTART + 6, RLENGTH - 6), v, "."); split(max, m, "."); \
	    if (v[1] * 1000 + v[2] > m[1] * 1000 + m[2]) print "  " $$NF " (glibc " v[1] "." v[2] ")" } \
	  match($$0, /GLIBCXX_[0-9.]+/) { split(substr($$0, RSTART + 8, RLENGTH - 8), v, "."); split(cxx, m, "."); \
	    if (v[3] > m[3]) print "  " $$NF " (libstdc++ GLIBCXX_" v[1] "." v[2] "." v[3] ")" }'); \
	if [ -n "$$new" ]; then printf '%s needs a newer glibc / libstdc++ than $(GLIBC_MAX) / $(GLIBCXX_MAX) for:\n%s\n%s\n' \
	  $@ "$$new" "(glibc: add them to GLIBC_WRAP and runtime/platform/linux_glibc.c)"; rm -f $@; exit 1; fi
endef
endif

# the bundled libraries' sources (see FFMPEG, SDL3 and SHADERC above): downloaded once, checked against their SHA-256
# FETCH(file, url, sha256)
define FETCH
$(1):
	@mkdir -p $$(dir $$@)
	curl -fL --retry 3 -o $$@.part $(2)
	echo "$(3)  $$@.part" | $(SHA256SUM) -c -
	mv -f $$@.part $$@
endef
ifeq ($(PLATFORM),ipad)
$(eval $(call FETCH,$(MVK_TAR),$(MVK_URL),$(MVK_SHA256)))
$(eval $(call FETCH,$(OPUS_TAR),$(OPUS_URL),$(OPUS_SHA256)))
endif
$(eval $(call FETCH,$(FFMPEG_TAR),https://ffmpeg.org/releases/ffmpeg-$(FFMPEG_VER).tar.xz,$(FFMPEG_SHA256)))
$(eval $(call FETCH,$(SDL3_TAR),https://github.com/libsdl-org/SDL/releases/download/release-$(SDL3_VER)/SDL3-$(SDL3_VER).tar.gz,$(SDL3_SHA256)))
$(eval $(call FETCH,third_party/shaderc/shaderc-$(SHADERC_VER).tar.gz,https://github.com/google/shaderc/archive/refs/tags/v$(SHADERC_VER).tar.gz,f06ce5bcca94e5df7f34e115743597d0ad2e13c5fe9213c67dc8c76031241947))
$(eval $(call FETCH,third_party/shaderc/glslang-$(GLSLANG_VER).tar.gz,https://github.com/KhronosGroup/glslang/archive/refs/tags/$(GLSLANG_VER).tar.gz,9c09b901149c729df745057dafa815278aaa101b84d2b6e14f16a42de52f97f2))
$(eval $(call FETCH,third_party/shaderc/SPIRV-Tools-$(SPIRV_VER).tar.gz,https://github.com/KhronosGroup/SPIRV-Tools/archive/refs/tags/vulkan-sdk-$(SPIRV_VER).tar.gz,e6c83a215538fbfd265ccf398d3877985055df1273dbed73912bd05307664688))
$(eval $(call FETCH,third_party/shaderc/SPIRV-Headers-$(SPIRV_VER).tar.gz,https://github.com/KhronosGroup/SPIRV-Headers/archive/refs/tags/vulkan-sdk-$(SPIRV_VER).tar.gz,5b3a0d099f5c7649e29c0938476c462e71d66ad89a0bde42fa1ba3eb476956c9))

# the bundled FFmpeg: configure, build into $(FFMPEG_DIR)
$(FFMPEG_DIR)/.built: $(FFMPEG_TAR)
	rm -rf $(FFMPEG_DIR) && mkdir -p $(FFMPEG_DIR)/src
	tar -xJf $< -C $(FFMPEG_DIR)/src --strip-components=1
	cd $(FFMPEG_DIR)/src && ./configure --prefix="$(abspath $(FFMPEG_DIR))" --cc=$(FFMPEG_CC) $(FFMPEG_CONF) > ../configure.log \
	    || { tail -20 ../configure.log; exit 1; }
	$(MAKE) -C $(FFMPEG_DIR)/src install > $(FFMPEG_DIR)/build.log || { tail -30 $(FFMPEG_DIR)/build.log; exit 1; }
	touch $@
	@echo "ffmpeg: FFmpeg $(FFMPEG_VER) (H.264 + AAC in MP4) built in $(FFMPEG_DIR)"

$(FFMPEG_LIBS): $(FFMPEG_DIR)/.built ;

# the bundled SDL3: configure (checking that it found SDL3_NEED), build, install into $(SDL3_DIR)
$(SDL3_DIR)/.built: $(SDL3_TAR)
	rm -rf $(SDL3_DIR) && mkdir -p $(SDL3_DIR)/src
	tar -xzf $< -C $(SDL3_DIR)/src --strip-components=1
	$(call CMAKE_BUILD,$(SDL3_DIR),-DCMAKE_INSTALL_PREFIX="$(abspath $(SDL3_DIR))" $(SDL3_CONF),--target install)
	@cd $(SDL3_DIR) && for n in $(SDL3_NEED); do grep -Eq "^-- +SDL_$${n} +\(Wanted: ON\): ON$$" configure.log || \
	    { echo "sdl3: SDL $(SDL3_VER) was configured without SDL_$$n: install its development files (README.md, Linux)"; exit 1; }; done
	touch $@
	@echo "sdl3: SDL $(SDL3_VER) built in $(SDL3_DIR)"

$(SDL3_DIR)/lib/libSDL3.a: $(SDL3_DIR)/.built ;

# the bundled shaderc: its release with glslang, SPIRV-Tools and SPIRV-Headers in its third_party/, built as one static
# library (shaderc_combined) into $(SHADERC_DIR)/lib, its header into $(SHADERC_DIR)/include
$(SHADERC_DIR)/.built: $(SHADERC_TARS)
	rm -rf $(SHADERC_DIR) && mkdir -p $(SHADERC_DIR)/src/third_party/glslang $(SHADERC_DIR)/src/third_party/spirv-tools \
	    $(SHADERC_DIR)/src/third_party/spirv-headers $(SHADERC_DIR)/lib $(SHADERC_DIR)/include
	tar -xzf $(word 1,$^) -C $(SHADERC_DIR)/src --strip-components=1
	tar -xzf $(word 2,$^) -C $(SHADERC_DIR)/src/third_party/glslang --strip-components=1
	tar -xzf $(word 3,$^) -C $(SHADERC_DIR)/src/third_party/spirv-tools --strip-components=1
	tar -xzf $(word 4,$^) -C $(SHADERC_DIR)/src/third_party/spirv-headers --strip-components=1
	$(call CMAKE_BUILD,$(SHADERC_DIR),$(SHADERC_CONF),--target shaderc_combined)
	cp $(SHADERC_DIR)/build/libshaderc/libshaderc_combined.a $(SHADERC_DIR)/lib/
	cp -r $(SHADERC_DIR)/src/libshaderc/include/shaderc $(SHADERC_DIR)/include/
	touch $@
	@echo "shaderc: shaderc $(SHADERC_VER) (glslang $(GLSLANG_VER), SPIRV-Tools $(SPIRV_VER)) built in $(SHADERC_DIR)"

$(SHADERC_DIR)/lib/libshaderc_combined.a: $(SHADERC_DIR)/.built ;

ifneq ($(FFMPEG),system)
$(O)/rt/hle/movie.o: $(FFMPEG_DIR)/.built
$(O)/rt/hle/movie.o: RTFLAGS += -I$(FFMPEG_DIR)/include
endif

# The licenses a copy of the game folder must carry, in $(B)/licenses: this program's own (LICENSE) and its
# THIRD_PARTY_NOTICES (code compiled in: LAS Recomp, Dear ImGui, cimgui, VulkanMemoryAllocator), FFmpeg's LGPL (in the
# executable), on Linux SDL3's and shaderc's (in the programs), and on Windows those of the MSYS2 packages behind the DLLs bundled and the libraries linked in
# (bundle: tools/bundle_dlls.py, which lists them all with their versions and sources in licenses/README.txt).
# The pipelines recorded in the common areas (extras/pipelines.list: the game's shader code hashes and render state,
# nothing of the game itself), built in the background on a first run: runtime/nvn/vulkan/exec.c "pipeline list"
# MHXX: none recorded yet (MHGU's list named GU's shaders): record one with MHGU_PIPELIST_EXPORT=<file> while playing
# the common areas and put it at extras/pipelines.list; without it the build and the release simply have none.
PIPELIST := $(wildcard extras/pipelines.list)
pipelist: $(if $(PIPELIST),$(B)/pipelines.list)
$(B)/pipelines.list: extras/pipelines.list
	@mkdir -p $(dir $@)
	cp $< $@

LICENSE_TXT = $(B)/licenses/LICENSE.txt $(B)/licenses/THIRD_PARTY_NOTICES.txt $(if $(AV_DEPS),$(B)/licenses/FFmpeg.txt) \
              $(if $(SDL_DEPS),$(B)/licenses/SDL3.txt) $(if $(SHADERC_DEPS),$(B)/licenses/shaderc.txt) \
              $(if $(filter 1,$(NULL_GPU)),,$(B)/licenses/Paperlogy.txt)
licenses: $(LICENSE_TXT)
$(B)/licenses/%.txt: %
	@mkdir -p $(dir $@)
	cp $< $@
$(B)/licenses/Paperlogy.txt: third_party/paperlogy/OFL.txt
	@mkdir -p $(dir $@)
	@{ echo "This program contains the font Paperlogy 5 Medium 1.001 (Copyright 2024 The PAPERLOGY Authors, PT& / Lee Juim,"; \
	   echo "https://freesentation.blog/paperlogy, https://github.com/Freesentation/paperlogy), unmodified, built in: the"; \
	   echo "Korean patch's Hangul is drawn from it (runtime/nvn/vulkan/hangulfont.c). It is under the SIL Open Font License 1.1 (below)."; \
	   echo; cat $<; } > $@
$(B)/licenses/FFmpeg.txt: $(FFMPEG_DIR)/.built
	@mkdir -p $(dir $@)
	@{ echo "This program contains FFmpeg $(FFMPEG_VER) (libavformat, libavcodec, libavutil), linked statically, under the"; \
	   echo "GNU Lesser General Public License 2.1 or later (below). Its source code is the release at"; \
	   echo "https://ffmpeg.org/releases/ffmpeg-$(FFMPEG_VER).tar.xz, built with the options in this program's Makefile (FFMPEG_CONF);"; \
	   echo "the program's own source is at https://github.com/morerokk/MHGURecomp, to rebuild it with a changed FFmpeg."; \
	   echo; cat $(FFMPEG_DIR)/src/COPYING.LGPLv2.1; } > $@

$(B)/licenses/SDL3.txt: $(SDL3_DIR)/.built
	@mkdir -p $(dir $@)
	@{ echo "This program contains SDL $(SDL3_VER), $(if $(ANDROID),as libSDL3.so,linked statically), under the zlib license (below). Its source code is"; \
	   echo "https://github.com/libsdl-org/SDL/releases/download/release-$(SDL3_VER)/SDL3-$(SDL3_VER).tar.gz."; \
	   echo; cat $(SDL3_DIR)/src/LICENSE.txt; } > $@
$(B)/licenses/shaderc.txt: $(SHADERC_DIR)/.built
	@mkdir -p $(dir $@)
	@{ echo "This program contains shaderc $(SHADERC_VER) with glslang $(GLSLANG_VER), SPIRV-Tools $(SPIRV_VER) and SPIRV-Headers"; \
	   echo "$(SPIRV_VER), linked statically, under their licenses (below: shaderc's and SPIRV-Tools' Apache License 2.0,"; \
	   echo "glslang's and SPIRV-Headers' own). Their source code is these releases on GitHub: google/shaderc,"; \
	   echo "KhronosGroup/glslang, KhronosGroup/SPIRV-Tools and KhronosGroup/SPIRV-Headers."; \
	   for f in LICENSE third_party/glslang/LICENSE.txt third_party/spirv-tools/LICENSE third_party/spirv-headers/LICENSE; do \
	     echo; echo "==== $$f"; echo; cat $(SHADERC_DIR)/src/$$f; done; } > $@

ifneq ($(PLATFORM),ipad)
$(GAMELIB): $(GEN_OBJ) | $(EXE)
	@mkdir -p $(O)
	$(CC) $(GAMELIB_LDFLAGS) -o $(O)/gamelib.tmp $^
	mv -f $(O)/gamelib.tmp $@
endif

PY := $(firstword $(wildcard tools/venv/Scripts/python.exe) $(wildcard tools/venv/bin/python) python3)

# The build folder is the game folder: mhgurecomp.exe starts from it on its own (runtime/main.c), with
# - bundle (Windows): the MSYS2 DLLs it needs beside it (tools/bundle_dlls.py; not the GPU driver's vulkan-1.dll)
# - data: the game files from $(GAME) in $(B)/data/exefs and $(B)/data/romfs, once (hard links where the file system
#   allows them - no second copy on disk, and deleting them leaves $(GAME) alone - else copies).
# Nothing else: a player copies it as a whole into their game folder (or over it: their settings, caches, mods/ and
# log.txt are written only when the game runs). run-game.bat runs it with those in run/ (MHGU_HOME), not here.
# (--with: MSYS2 packages linked into the executable or into a bundled DLL, whose licenses go along too: the static
# GCC runtime, VulkanMemoryAllocator, and glslang / SPIRV-Tools inside shaderc's DLL)
LICENSE_PKGS := libstdc++ libgcc libwinpthread vulkan-memory-allocator glslang spirv-tools zlib $(if $(OPUS_LIBS),opus)
bundle: $(EXE) $(if $(GEN_SRC),$(GAMELIB))
	@$(PY) tools/bundle_dlls.py "$$(cygpath -m "$$(dirname "$$(command -v $(CC))")")" $(B) $(EXE) $(if $(GEN_SRC),$(GAMELIB)) \
	    --licenses $(B)/licenses --with $(LICENSE_PKGS)

# (macOS: APFS clones, as free as hard links, which BSD cp can't make for a folder)
CPLINK := $(if $(filter darwin,$(PLATFORM)),cp -cR,cp -rl)
data: $(B)/data/.complete
$(B)/data/.complete:
	@if [ ! -f "$(GAME)/exefs/main" ] || [ ! -d "$(GAME)/romfs" ]; then \
	    echo "data: no game files in $(GAME) (make GAME=<folder with exefs/ and romfs/>): $(B)/data left empty"; \
	else \
	    mkdir -p $(B)/data && for d in exefs romfs; do \
	        rm -rf "$(B)/data/$$d.tmp"; \
	        $(CPLINK) "$(GAME)/$$d" "$(B)/data/$$d.tmp" 2>/dev/null || { rm -rf "$(B)/data/$$d.tmp"; \
	            echo "data: no hard links here, copying $$d"; cp -r "$(GAME)/$$d" "$(B)/data/$$d.tmp"; } || exit 1; \
	        rm -rf "$(B)/data/$$d" && mv "$(B)/data/$$d.tmp" "$(B)/data/$$d" || exit 1; \
	    done && touch $@ && echo "data: game files in $(B)/data"; \
	fi

gen:
	"$(PY)" tools/gen.py sdk "$(GAME)/exefs/sdk" 0x02400000 "$(GEN)/sdk" --hle runtime/hle/hle_symbols.txt
	"$(PY)" tools/gen.py main "$(GAME)/exefs/main" 0x00200000 "$(GEN)/main"

# macOS: a self-contained app of the build (tools/make_app.py): runtime, game code, game files (APFS clones), the
# libraries of $(DEPS) and MoltenVK; it writes to ~/Library/Application Support/MHXXRecomp. For you only: never share it.
APP ?= app/MHXXRecomp.app
app: all
	"$(PY)" tools/make_app.py --libs "$(DEPS)/lib" "$(B)" "$(GAME)" "$(APP)"

# macOS: the libraries of $(DEPS), built for macOS $(MACOS_MIN) (tools/macos_deps.sh; once, before the first build)
macos-deps:
	sh tools/macos_deps.sh $(DEPS) $(MACOS_MIN)

# macOS release: make release VERSION=0.11.1 makes release/MHXXRecomp.app of the runtime with no game code or game
# files in it, zipped as release/macOS-MHXXRecomp.$(VERSION).zip. Players put their game files in
# ~/Library/Application Support/MHXXRecomp/data and the app builds the game code from them on their Mac
# (tools/build_gamecode.py, with GENFLAGS and GAMELIB_ID). Needs no game files or generated code here.
REL_APP := release/MHXXRecomp.app
REL_ZIP := release/macOS-MHXXRecomp.$(VERSION).zip
release: $(EXE)
	@for l in sdl3 vulkan-loader shaderc ffmpeg opus; do [ "$$(cat $(DEPS)/.$$l 2>/dev/null)" = "$(MACOS_MIN)" ] || \
	    { echo "release: $$l for macOS $(MACOS_MIN) is not in $(DEPS): make macos-deps first"; exit 1; }; done
	python3 tools/make_app.py --release --version $(VERSION) --min-macos $(MACOS_MIN) --libs $(DEPS)/lib \
	    --gen-flags '$(GENFLAGS)' --gamelib-id $(GAMELIB_ID) $(B) $(REL_APP)
	ditto -c -k --keepParent $(REL_APP) $(REL_ZIP).tmp && mv -f $(REL_ZIP).tmp $(REL_ZIP)
	@echo "release: $(REL_ZIP)"

# differential test of the recompiler against Unicorn (tools/test_lift.py)
test-lift:
	"$(PY)" tools/test_lift.py "$(GAME)/exefs/main" 0x00200000 --tests 6000
	"$(PY)" tools/test_lift.py "$(GAME)/exefs/sdk" 0x02400000 --tests 6000

runtime-objs: $(RT_OBJ)

clean:  # (keeps $(B)/data, and the settings, caches and saves wherever the game ran)
	rm -rf $(O) $(B)/*.dll $(B)/*.so $(B)/*.dylib $(EXE) $(B)/mhxx-launcher$(if $(filter windows,$(PLATFORM)),.exe) $(TEXEXTRACT) $(B)/vkprobe.exe

# make dist VERSION=0.10.4: the release archive of the build folder, for GitHub (tools/dist.py): in $(DIST)/,
# Windows-MHGURecomp.<version>.zip or Linux-MHGURecomp.<version>.tar.gz (permissions kept), holding the programs,
# the game code, the DLLs, licenses/, BONUS (the donor save for bonus/system, when given) and the empty folders the
# player fills; never the game files, mods, settings or caches of $(B). It prints each archive's size and SHA-256.
# On Windows, with the Android SDK installed (android/android.mk), it then makes the Android one too (android/apk.mk):
# Android-MHGURecomp.<version>.apk, arm64 only, signed with the release key. ANDROID_DIST= leaves it out.
DIST  ?= dist
BONUS ?= $(wildcard $(B)/bonus/system)
ANDROID_DIST ?= $(if $(filter windows,$(PLATFORM)),$(wildcard $(if $(ANDROID_HOME),$(shell cygpath -u '$(ANDROID_HOME)'),/c/Android/Sdk)/ndk/*))
CHECK_VERSION = @echo '$(VERSION)' | grep -Eq '^[0-9]+(\.[0-9]+)*$$' || \
	{ echo "dist: '$(VERSION)' is not a release version: make dist VERSION=<the release's tag, e.g. 0.10.4>"; exit 1; }
ifeq ($(filter android ipad,$(PLATFORM)),)
dist: all
	$(CHECK_VERSION)
	$(PY) tools/dist.py $(B) $(DIST) $(PLATFORM) $(VERSION) $(if $(BONUS),--bonus "$(BONUS)")
	$(if $(ANDROID_DIST),$(MAKE) PLATFORM=android ABI=arm64-v8a dist $(if $(BONUS),BONUS="$(abspath $(BONUS))"),@echo "dist: no Android SDK: no APK")
endif

# mhxx-texextract: every texture in the game files as PNG, named as [Graphics] TextureDump names them
# (tools/texextract/texextract.c): make texextract, then
#   build/mhxx-texextract <romfs folder> <output folder> [<mod romfs folder> ...]
comma := ,
TEXEXTRACT := $(B)/mhxx-texextract$(if $(filter windows,$(PLATFORM)),.exe)
TEXEXTRACT_SRC := tools/texextract/texextract.c runtime/nvn/tegra.c runtime/nvn/formats.c runtime/nvn/bcn.c runtime/nvn/astc.c
.PHONY: texextract
texextract: $(TEXEXTRACT)
$(TEXEXTRACT): $(TEXEXTRACT_SRC) runtime/nvn/tegra.h runtime/nvn/bcn.h runtime/nvn/astc.h
	@mkdir -p $(dir $@)
	$(CC) -O2 -pthread -o $@ $(TEXEXTRACT_SRC) $(if $(filter windows,$(PLATFORM)),-fuse-ld=lld -static-libgcc -Wl$(comma)-Bstatic -lz -lwinpthread -Wl$(comma)-Bdynamic,-lz)

# mhxx-gumanifest: MHGU 1.4.0's fingerprints for GU data mods (runtime/gumods.c), from your own MHGU game files:
#   make gumanifest, then build/mhxx-gumanifest <MHGU romfs folder>   (writes extras/gu140.idx; numbers only)
GUMANIFEST := $(B)/mhxx-gumanifest$(if $(filter windows,$(PLATFORM)),.exe)
GUMANIFEST_SRC := tools/gumanifest/gumanifest.c runtime/nvn/textex.c runtime/nvn/tegra.c runtime/nvn/formats.c runtime/nvn/bcn.c runtime/nvn/astc.c
.PHONY: gumanifest
gumanifest: $(GUMANIFEST)
$(GUMANIFEST): $(GUMANIFEST_SRC) runtime/nvn/textex.h runtime/nvn/tegra.h runtime/nvn/bcn.h
	@mkdir -p $(dir $@)
	$(CC) -O2 -o $@ $(GUMANIFEST_SRC) $(if $(filter windows,$(PLATFORM)),-fuse-ld=lld -static-libgcc -Wl$(comma)-Bstatic -lz -Wl$(comma)-Bdynamic,-lz)

# mhxx-launcher: the launcher (tools/launcher: settings before the game, game file setup, high-resolution textures,
# the update), built by its own script (incremental; its objects in $(O)/launcher)
.PHONY: launcher
launcher: $(LIB_STAMPS)
	B=$(B) O=$(O) sh tools/launcher/build.sh

.PHONY: all app macos-deps release gen test-lift runtime-objs clean bundle data licenses pipelist dist FORCE

ifeq ($(PLATFORM),android)
include android/apk.mk
endif

# Exercise real ImGui navigation without a game dump or graphics device.
PANEL_TEST_DEPS := $(O)/rt/modorder.o $(O)/rt/arcmerge.o $(O)/rt/config.o $(O)/rt/config_store.o $(O)/rt/log.o $(O)/imgui/imgui/imgui.o $(O)/imgui/imgui/imgui_draw.o $(O)/imgui/imgui/imgui_tables.o $(O)/imgui/imgui/imgui_widgets.o $(LIB_STAMPS)
.PHONY: test-settings-panel
test-settings-panel: $(O)/rt/settings_panel.o $(PANEL_TEST_DEPS)
	@mkdir -p $(O)/settings-test
	$(CXX) $(IMGUIFLAGS) -Iruntime tests/test_settings_panel.cpp $(filter %.o,$^) $(TEST_LDFLAGS) $(SDL_LIBS) -lz -o $(O)/settings-test/test-settings-panel$(if $(filter windows,$(PLATFORM)),.exe)
	$(O)/settings-test/test-settings-panel$(if $(filter windows,$(PLATFORM)),.exe)

ifeq ($(PLATFORM),darwin)
# Run the iPad layout and touch input on the host with isolated settings fixtures.
.PHONY: test-ipad-settings-panel
test-ipad-settings-panel: $(filter-out $(O)/rt/config.o,$(PANEL_TEST_DEPS))
	@mkdir -p $(O)/settings-test/ipad
	$(CC) $(RTFLAGS) -DMHXX_IPAD -c runtime/config.c -o $(O)/settings-test/ipad/config.o
	$(CXX) $(IMGUIFLAGS) -DMHXX_IPAD -Iruntime tests/test_settings_panel.cpp runtime/settings_panel.cpp $(O)/settings-test/ipad/config.o $(filter %.o,$^) $(TEST_LDFLAGS) $(SDL_LIBS) -lz -o $(O)/settings-test/ipad/test-panel
	cd $(O)/settings-test/ipad && ./test-panel
endif

# Translation coverage for both host-menu languages; no game files required.
.PHONY: test-settings-locale
test-settings-locale:
	$(PY) tests/test_settings_locale.py

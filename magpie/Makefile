# Where the Rack SDK is, 2.6 or later.
RACK_DIR ?= $(HOME)/rack_sdk

RACK_DIR := $(RACK_DIR)
include $(RACK_DIR)/arch.mk

SOURCES += $(wildcard src/*.cpp)
ifdef ARCH_MAC
	SOURCES += $(wildcard src/*.mm)
	LDFLAGS += -framework AppKit
endif
DISTRIBUTABLES += res LICENSE NOTICE
EXTRA_FLAGS := -Wall -Wextra -Wno-unused-parameter
FLAGS += $(EXTRA_FLAGS)

include $(RACK_DIR)/plugin.mk

TESTFLAGS := -std=c++17 -Wno-deprecated-declarations -O1 -g $(EXTRA_FLAGS) -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include -Isrc
TESTLINK := -L$(RACK_DIR) -lRack -undefined dynamic_lookup

build/make_panel: scripts/make_panel.cpp $(wildcard src/*Layout.hpp)
	@mkdir -p build
	$(CXX) -std=c++17 -O1 -I$(RACK_DIR)/dep/include -Isrc $< -o $@

# Rebuilds the SVGs in res from src/*Layout.hpp.
art: build/make_panel
	build/make_panel scripts res

# The core logic builds without Rack at all.
build/test_core build/test_cv8_core build/test_drum_cv_core build/test_capture_core: build/%: tests/%.cpp tests/check.hpp $(wildcard src/*Core.hpp)
	@mkdir -p build
	$(CXX) -std=c++17 -O1 -g $(EXTRA_FLAGS) -Isrc $< -o $@

build/test_%: tests/test_%.cpp $(wildcard src/*)
	@mkdir -p build
	$(CXX) $(TESTFLAGS) $< $(filter-out src/plugin.cpp src/PadStrip.cpp,$(wildcard src/*.cpp src/*.mm)) $(TESTLINK) -framework OpenGL -framework AppKit -o $@
	install_name_tool -change libRack.dylib $(abspath $(RACK_DIR))/libRack.dylib $@
	codesign -f -s - $@

build/test_drag_out: tests/test_drag_out.mm src/DragOutMac.mm src/DragOutMac.hpp src/DragOut.hpp tests/check.hpp
	@mkdir -p build
	$(CXX) -std=c++17 -O1 -g $(EXTRA_FLAGS) -Isrc $< src/DragOutMac.mm -framework AppKit -o $@

test: build/test_drag_out build/test_core build/test_cv8_core build/test_drum_cv_core build/test_capture_core build/test_module build/test_cv8_module build/test_drum_cv_module build/test_capture_module build/test_draw
	build/test_drag_out
	build/test_core
	build/test_cv8_core
	build/test_drum_cv_core
	build/test_capture_core
	build/test_module
	build/test_cv8_module
	build/test_drum_cv_module
	build/test_capture_module
	build/test_draw build/panel.png build/drum-cv.png build/capture.png

.PHONY: art test

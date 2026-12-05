# Build on the Pi:  make RACK_DIR=/path/to/your/Rack   (your Rack source tree or a Rack SDK)
# Install:          make install RACK_DIR=...
RACK_DIR ?= ../..

FLAGS += -Icommon -I../common
SOURCES += $(wildcard src/*.cpp)
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

include $(RACK_DIR)/arch.mk
ifdef ARCH_WIN
	LDFLAGS += -lws2_32
endif
ifdef ARCH_LIN
	LDFLAGS += -pthread
endif

include $(RACK_DIR)/plugin.mk

#!/usr/bin/make -f
# Build with:   make DPF_PATH=/path/to/DPF
# Windows cross-build from Linux:
#   make WINDOWS=true CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix DPF_PATH=...

DPF_PATH ?= ../dpf
NAME = RackBridgeSend
FILES_DSP = RackBridgeSend.cpp
FILES_UI  = RackBridgeSendUI.cpp

DPF_TARGET_DIR = bin
DPF_BUILD_DIR  = build

include $(DPF_PATH)/Makefile.plugins.mk

ifeq ($(WINDOWS),true)
LINK_FLAGS += -lws2_32 -static -static-libgcc -static-libstdc++
endif

TARGETS += vst3

all: $(TARGETS)

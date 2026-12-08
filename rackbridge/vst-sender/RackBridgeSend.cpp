// RackBridge Send — VST3 instrument for Ableton Live. The plugin itself is in RackBridgeSendPlugin.hpp,
// its window in RackBridgeSendUI.cpp.

#include "RackBridgeSendPlugin.hpp"

START_NAMESPACE_DISTRHO

Plugin* createPlugin() { return new RackBridgeSend(); }

END_NAMESPACE_DISTRHO

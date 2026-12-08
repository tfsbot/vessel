#include "plugin.hpp"

Plugin* pluginInstance;
std::atomic<int> gTouchPort{0};

void init(Plugin* p) {
	pluginInstance = p;
	p->addModel(modelReceiver);
	p->addModel(modelTouchPanel);
}

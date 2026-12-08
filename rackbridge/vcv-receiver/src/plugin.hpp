#pragma once
#include <rack.hpp>
#include <atomic>

using namespace rack;

extern Plugin* pluginInstance;
extern Model* modelTouchPanel;
extern Model* modelReceiver;

// Port of the Touch Panel page in this patch (0 = none). The Receiver tells the plugin in
// Ableton, so it can show and automate the touch controls.
extern std::atomic<int> gTouchPort;

// Panel text drawn with the Rack UI font (so no text-to-path SVG work is needed).
struct PanelLabel : widget::Widget {
	std::string text;
	float fontSize;
	NVGcolor color;
	PanelLabel(Vec centerMm, std::string text, float fontSize = 7.f, NVGcolor color = nvgRGB(0xdd, 0xe3, 0xee))
		: text(text), fontSize(fontSize), color(color) {
		box.size = Vec(400, 14);
		box.pos = mm2px(centerMm).minus(box.size.div(2));
	}
	void draw(const DrawArgs& args) override {
		std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
		if (!font || font->handle < 0) return;
		nvgFontFaceId(args.vg, font->handle);
		nvgFontSize(args.vg, fontSize);
		nvgFillColor(args.vg, color);
		nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
		nvgText(args.vg, box.size.x / 2, box.size.y / 2, text.c_str(), NULL);
	}
};

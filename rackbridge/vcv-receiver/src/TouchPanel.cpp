// Touch Panel: design a touchscreen performance page inside VCV Rack and serve it to the Pi's display.
//
// Threads
//   UI thread     - editor (canvas + menus), mapping learn, builds layout/value JSON for the server
//   server thread - TouchServer: HTTP + WebSocket, pushes JSON, receives "set" commands
//   audio thread  - process(): applies set commands to mapped params (same pattern as Core MIDI-Map)

#include "plugin.hpp"
#include "TouchServer.hpp"

#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>

#ifndef _WIN32
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#endif

namespace {

constexpr int MAX_CONTROLS = 48;
constexpr int NUM_HANDLES = MAX_CONTROLS * 2; // control i uses handles 2i (main / X) and 2i+1 (Y of XY pad)

enum CtlType { CT_FADER, CT_KNOB, CT_BUTTON, CT_TOGGLE, CT_XY, CT_COUNT };
const char* TYPE_NAMES[CT_COUNT] = {"Fader", "Knob", "Button (momentary)", "Toggle", "XY pad"};
const char* TYPE_IDS[CT_COUNT] = {"fader", "knob", "button", "toggle", "xy"};
const int TYPE_SLOTS[CT_COUNT] = {1, 1, 1, 1, 2};
const int TYPE_DEFAULT_W[CT_COUNT] = {1, 2, 2, 2, 3};
const int TYPE_DEFAULT_H[CT_COUNT] = {3, 2, 1, 1, 3};

struct Swatch { const char* name; uint32_t rgb; };
const Swatch COLORS[] = {
	{"Orange", 0xe8743b}, {"Green", 0x19a979}, {"Pink", 0xed4a7b}, {"Purple", 0x945ecf},
	{"Teal", 0x13a4b4}, {"Blue", 0x525df4}, {"Magenta", 0xbf399e}, {"Slate", 0x6c8893},
};
constexpr int NUM_COLORS = 8;

struct ScreenPreset { const char* name; int w, h; };
const ScreenPreset SCREENS[] = {
	{"800 × 480 landscape", 800, 480},
	{"480 × 800 portrait", 480, 800},
	{"1024 × 600 landscape", 1024, 600},
	{"1280 × 720 landscape (Touch Display 2)", 1280, 720},
	{"720 × 1280 portrait (Touch Display 2)", 720, 1280},
};
const uint16_t PORTS[] = {9080, 9081, 9082, 9083, 8080};

NVGcolor rgb(uint32_t c, float a = 1.f) {
	return nvgRGBAf(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f, a);
}

std::string hexColor(uint32_t c) {
	char b[8];
	std::snprintf(b, sizeof b, "#%06x", c & 0xffffff);
	return b;
}

std::string jsonStr(const std::string& s) {
	std::string o = "\"";
	for (unsigned char ch : s) {
		switch (ch) {
		case '"': o += "\\\""; break;
		case '\\': o += "\\\\"; break;
		case '\n': o += "\\n"; break;
		case '\r': break;
		case '\t': o += "\\t"; break;
		default:
			if (ch < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", ch); o += b; }
			else o += (char)ch;
		}
	}
	return o + "\"";
}

std::vector<std::string> localAddresses() {
	std::vector<std::string> out;
#ifndef _WIN32
	ifaddrs* ifs = nullptr;
	if (getifaddrs(&ifs) == 0) {
		for (ifaddrs* i = ifs; i; i = i->ifa_next) {
			if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
			char buf[INET_ADDRSTRLEN];
			inet_ntop(AF_INET, &((sockaddr_in*)i->ifa_addr)->sin_addr, buf, sizeof buf);
			if (std::string(buf).rfind("127.", 0) == 0) continue;
			out.push_back(std::string(buf) + " (" + i->ifa_name + ")");
		}
		freeifaddrs(ifs);
	}
#endif
	return out;
}

} // namespace

struct Control {
	bool used = false;
	int type = CT_FADER;
	int page = 0;
	int x = 0, y = 0, w = 1, h = 3;
	std::string label;
	int color = 0;
};

struct TouchPanel : Module {
	enum ParamId { PARAMS_LEN };
	enum InputId { INPUTS_LEN };
	enum OutputId { OUTPUTS_LEN };
	enum LightId { LIGHTS_LEN };

	// ---- layout (edited on the UI thread; mutex only guards against concurrent JSON save) ----
	std::mutex layoutMutex;
	int screenW = 800, screenH = 480, cols = 8, rows = 5;
	std::vector<std::string> pages{"Main"};
	Control ctl[MAX_CONTROLS];
	uint16_t port = 9080;
	int nextColor = 0;

	ParamHandle handles[NUM_HANDLES];

	// ---- server thread -> audio thread ----
	struct Cmd { int h; float v; };
	static constexpr uint32_t CMD_N = 2048;
	Cmd cmds[CMD_N];
	std::atomic<uint32_t> cmdWr{0}, cmdRd{0};

	touch::TouchServer server;
	bool serverStarted = false;

	// ---- UI-thread state ----
	int editPage = 0;
	int learning = -1;          // handle waiting for a touched param
	float uiValue[NUM_HANDLES]; // normalized, -1 = unmapped
	double lastValuesTime = 0, lastLayoutTime = 0;

	TouchPanel() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		for (int i = 0; i < NUM_HANDLES; ++i) {
			handles[i].color = rgb(COLORS[(i / 2) % NUM_COLORS].rgb);
			APP->engine->addParamHandle(&handles[i]);
			uiValue[i] = -1.f;
		}
		server.onSet = [this](int h, float v) {
			const uint32_t w = cmdWr.load(std::memory_order_relaxed);
			if (w - cmdRd.load(std::memory_order_acquire) >= CMD_N) return; // full: drop
			cmds[w % CMD_N] = {h, v};
			cmdWr.store(w + 1, std::memory_order_release);
		};
	}

	~TouchPanel() override {
		int mine = port;
		gTouchPort.compare_exchange_strong(mine, 0);
		server.stop();
		for (int i = 0; i < NUM_HANDLES; ++i) APP->engine->removeParamHandle(&handles[i]);
	}

	// ---------------------------------------------------------------- audio thread
	void process(const ProcessArgs& args) override {
		uint32_t r = cmdRd.load(std::memory_order_relaxed);
		const uint32_t w = cmdWr.load(std::memory_order_acquire);
		for (; r != w; ++r) {
			const Cmd c = cmds[r % CMD_N];
			if (c.h < 0 || c.h >= NUM_HANDLES) continue;
			Module* m = handles[c.h].module;
			if (!m) continue;
			const int pid = handles[c.h].paramId;
			if (pid < 0 || pid >= (int)m->paramQuantities.size()) continue;
			ParamQuantity* pq = m->paramQuantities[pid];
			if (!pq || !pq->isBounded()) continue;
			float v = math::rescale(math::clamp(c.v, 0.f, 1.f), 0.f, 1.f, pq->getMinValue(), pq->getMaxValue());
			if (pq->snapEnabled) v = std::round(v);
			pq->setImmediateValue(v);
		}
		cmdRd.store(r, std::memory_order_release);
	}

	// ---------------------------------------------------------------- layout helpers (UI thread)
	bool fits(int self, int page, int x, int y, int w, int h) const {
		if (x < 0 || y < 0 || w < 1 || h < 1 || x + w > cols || y + h > rows) return false;
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			if (i == self || !ctl[i].used || ctl[i].page != page) continue;
			const Control& o = ctl[i];
			if (x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h) return false;
		}
		return true;
	}

	bool findFree(int page, int& w, int& h, int& outX, int& outY, int preferX = 0, int preferY = 0) const {
		// Try the preferred cell first, then scan; shrink the size if nothing fits.
		for (int shrink = 0; shrink < 2; ++shrink) {
			if (fits(-1, page, preferX, preferY, w, h)) { outX = preferX; outY = preferY; return true; }
			for (int y = 0; y < rows; ++y)
				for (int x = 0; x < cols; ++x)
					if (fits(-1, page, x, y, w, h)) { outX = x; outY = y; return true; }
			w = 1; h = 1;
		}
		return false;
	}

	int addControl(int type, int page, int x = 0, int y = 0) {
		int idx = -1;
		for (int i = 0; i < MAX_CONTROLS; ++i) if (!ctl[i].used) { idx = i; break; }
		if (idx < 0) return -1;
		int w = std::min(TYPE_DEFAULT_W[type], cols), h = std::min(TYPE_DEFAULT_H[type], rows), px, py;
		if (!findFree(page, w, h, px, py, x, y)) return -1;
		std::lock_guard<std::mutex> lk(layoutMutex);
		Control& c = ctl[idx];
		c = Control();
		c.used = true;
		c.type = type;
		c.page = page;
		c.x = px; c.y = py; c.w = w; c.h = h;
		c.color = nextColor;
		nextColor = (nextColor + 1) % NUM_COLORS;
		setColor(idx, c.color);
		return idx;
	}

	void removeControl(int i) {
		unmap(2 * i);
		unmap(2 * i + 1);
		std::lock_guard<std::mutex> lk(layoutMutex);
		ctl[i] = Control();
	}

	int duplicateControl(int i) {
		const Control src = ctl[i];
		int j = addControl(src.type, src.page, src.x + src.w, src.y);
		if (j < 0) return -1;
		std::lock_guard<std::mutex> lk(layoutMutex);
		ctl[j].label = src.label;
		ctl[j].color = src.color;
		int w = src.w, h = src.h;
		if (fits(j, ctl[j].page, ctl[j].x, ctl[j].y, w, h)) { ctl[j].w = w; ctl[j].h = h; }
		setColor(j, src.color);
		return j;
	}

	void setColor(int i, int color) {
		ctl[i].color = color;
		handles[2 * i].color = rgb(COLORS[color].rgb);
		handles[2 * i + 1].color = rgb(COLORS[color].rgb);
	}

	void setType(int i, int type) {
		if (TYPE_SLOTS[type] < 2) unmap(2 * i + 1);
		std::lock_guard<std::mutex> lk(layoutMutex);
		ctl[i].type = type;
	}

	void setGrid(int c, int r) {
		std::lock_guard<std::mutex> lk(layoutMutex);
		cols = c;
		rows = r;
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			if (!ctl[i].used) continue;
			Control& k = ctl[i];
			k.w = std::min(k.w, cols);
			k.h = std::min(k.h, rows);
			k.x = std::min(k.x, cols - k.w);
			k.y = std::min(k.y, rows - k.h);
		}
	}

	void addPage() {
		std::lock_guard<std::mutex> lk(layoutMutex);
		pages.push_back("Page " + std::to_string(pages.size() + 1));
		editPage = (int)pages.size() - 1;
	}

	void deletePage(int p) {
		if (pages.size() <= 1) return;
		for (int i = 0; i < MAX_CONTROLS; ++i)
			if (ctl[i].used && ctl[i].page == p) removeControl(i);
		std::lock_guard<std::mutex> lk(layoutMutex);
		for (int i = 0; i < MAX_CONTROLS; ++i)
			if (ctl[i].used && ctl[i].page > p) --ctl[i].page;
		pages.erase(pages.begin() + p);
		editPage = std::min(editPage, (int)pages.size() - 1);
	}

	void movePage(int p, int dir) {
		const int q = p + dir;
		if (q < 0 || q >= (int)pages.size()) return;
		std::lock_guard<std::mutex> lk(layoutMutex);
		std::swap(pages[p], pages[q]);
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			if (!ctl[i].used) continue;
			if (ctl[i].page == p) ctl[i].page = q;
			else if (ctl[i].page == q) ctl[i].page = p;
		}
		editPage = q;
	}

	void clearAll() {
		for (int i = 0; i < MAX_CONTROLS; ++i) if (ctl[i].used) removeControl(i);
		std::lock_guard<std::mutex> lk(layoutMutex);
		pages = {"Main"};
		editPage = 0;
	}

	// ---------------------------------------------------------------- mapping (UI thread)
	void map(int h, int64_t moduleId, int paramId) {
		APP->engine->updateParamHandle(&handles[h], moduleId, paramId, true);
	}
	void unmap(int h) {
		if (handles[h].moduleId >= 0) APP->engine->updateParamHandle(&handles[h], -1, 0, true);
		if (learning == h) learning = -1;
	}
	void startLearn(int h) {
		learning = h;
		APP->scene->rack->setTouchedParam(NULL); // ignore whatever was touched before
	}

	ParamQuantity* mappedQuantity(int h) {
		Module* m = handles[h].module;
		if (!m) return nullptr;
		const int pid = handles[h].paramId;
		if (pid < 0 || pid >= (int)m->paramQuantities.size()) return nullptr;
		return m->paramQuantities[pid];
	}

	std::string mapName(int h) {
		if (handles[h].moduleId < 0) return "";
		Module* m = handles[h].module;
		if (!m) return "(missing module)";
		ParamQuantity* pq = mappedQuantity(h);
		return m->model->name + " › " + (pq ? pq->getLabel() : "?");
	}

	std::string paramShortName(int h) {
		ParamQuantity* pq = mappedQuantity(h);
		return pq ? pq->getLabel() : "";
	}

	// ---------------------------------------------------------------- per-frame UI work
	void uiStep() {
		if (!serverStarted || server.port() != port) {
			std::string html;
			std::ifstream f(asset::plugin(pluginInstance, "res/touch.html"), std::ios::binary);
			std::stringstream ss;
			ss << f.rdbuf();
			html = ss.str();
			if (html.empty()) html = "<h1>touch.html missing from the RackBridge plugin's res folder</h1>";
			server.start(port, html);
			serverStarted = true;
		}
		if (!server.listenFailed) gTouchPort = port;

		if (learning >= 0) {
			ParamWidget* tp = APP->scene->rack->getTouchedParam();
			if (tp && tp->module && tp->module != this) {
				APP->scene->rack->setTouchedParam(NULL);
				map(learning, tp->module->id, tp->paramId);
				learning = -1;
			}
		}

		const double now = system::getTime();
		if (now - lastValuesTime >= 1.0 / 30.0) {
			lastValuesTime = now;
			std::string v = "{\"t\":\"values\",\"v\":[";
			bool first = true;
			for (int i = 0; i < MAX_CONTROLS; ++i) {
				for (int s = 0; s < 2; ++s) {
					const int h = 2 * i + s;
					ParamQuantity* pq = (ctl[i].used && s < TYPE_SLOTS[ctl[i].type]) ? mappedQuantity(h) : nullptr;
					if (!pq || !pq->isBounded()) { uiValue[h] = -1.f; continue; }
					uiValue[h] = pq->getScaledValue();
					std::string text = pq->getDisplayValueString();
					const std::string unit = pq->getUnit();
					if (!unit.empty()) text += (unit[0] == ' ' ? "" : " ") + unit;
					char num[32];
					std::snprintf(num, sizeof num, "%.4f", uiValue[h]);
					v += (first ? "[" : ",[") + std::to_string(h) + "," + num + "," + jsonStr(text) + "]";
					first = false;
				}
			}
			v += "]}";
			server.setValues(v);
		}
		if (now - lastLayoutTime >= 0.25) { // cheap; the server only sends when it actually changed
			lastLayoutTime = now;
			server.setLayout(layoutJson());
		}
	}

	std::string layoutJson() {
		std::string j = "{\"t\":\"layout\",\"cols\":" + std::to_string(cols) + ",\"rows\":" + std::to_string(rows) + ",\"pages\":[";
		for (size_t p = 0; p < pages.size(); ++p) j += (p ? "," : "") + jsonStr(pages[p]);
		j += "],\"controls\":[";
		bool first = true;
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			const Control& c = ctl[i];
			if (!c.used) continue;
			j += first ? "{" : ",{";
			first = false;
			j += "\"i\":" + std::to_string(i) + ",\"type\":\"" + TYPE_IDS[c.type] + "\",\"page\":" + std::to_string(c.page)
				+ ",\"x\":" + std::to_string(c.x) + ",\"y\":" + std::to_string(c.y) + ",\"w\":" + std::to_string(c.w) + ",\"h\":" + std::to_string(c.h)
				+ ",\"label\":" + jsonStr(c.label.empty() ? paramShortName(2 * i) : c.label) + ",\"color\":\"" + hexColor(COLORS[c.color].rgb) + "\",\"maps\":[";
			for (int s = 0; s < TYPE_SLOTS[c.type]; ++s) {
				const int h = 2 * i + s;
				const bool ok = handles[h].module != nullptr;
				j += (s ? "," : "") + std::string("{\"h\":") + std::to_string(ok ? h : -1) + ",\"name\":" + jsonStr(mapName(h)) + "}";
			}
			j += "]}";
		}
		return j + "]}";
	}

	// ---------------------------------------------------------------- persistence
	json_t* dataToJson() override {
		std::lock_guard<std::mutex> lk(layoutMutex);
		json_t* root = json_object();
		json_object_set_new(root, "screenW", json_integer(screenW));
		json_object_set_new(root, "screenH", json_integer(screenH));
		json_object_set_new(root, "cols", json_integer(cols));
		json_object_set_new(root, "rows", json_integer(rows));
		json_object_set_new(root, "port", json_integer(port));
		json_t* pagesJ = json_array();
		for (auto& p : pages) json_array_append_new(pagesJ, json_string(p.c_str()));
		json_object_set_new(root, "pages", pagesJ);
		json_t* ctlJ = json_array();
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			const Control& c = ctl[i];
			if (!c.used) continue;
			json_t* o = json_object();
			json_object_set_new(o, "type", json_string(TYPE_IDS[c.type]));
			json_object_set_new(o, "page", json_integer(c.page));
			json_object_set_new(o, "x", json_integer(c.x));
			json_object_set_new(o, "y", json_integer(c.y));
			json_object_set_new(o, "w", json_integer(c.w));
			json_object_set_new(o, "h", json_integer(c.h));
			json_object_set_new(o, "label", json_string(c.label.c_str()));
			json_object_set_new(o, "color", json_integer(c.color));
			json_t* maps = json_array();
			for (int s = 0; s < TYPE_SLOTS[c.type]; ++s) {
				json_t* m = json_object();
				json_object_set_new(m, "moduleId", json_integer(handles[2 * i + s].moduleId));
				json_object_set_new(m, "paramId", json_integer(handles[2 * i + s].paramId));
				json_array_append_new(maps, m);
			}
			json_object_set_new(o, "maps", maps);
			json_array_append_new(ctlJ, o);
		}
		json_object_set_new(root, "controls", ctlJ);
		return root;
	}

	void dataFromJson(json_t* root) override {
		for (int h = 0; h < NUM_HANDLES; ++h) APP->engine->updateParamHandle_NoLock(&handles[h], -1, 0, true);
		std::vector<std::pair<int, std::pair<int64_t, int>>> maps;
		{
			std::lock_guard<std::mutex> lk(layoutMutex);
			auto geti = [&](json_t* o, const char* k, int def) { json_t* v = json_object_get(o, k); return v ? (int)json_integer_value(v) : def; };
			screenW = geti(root, "screenW", 800);
			screenH = geti(root, "screenH", 480);
			cols = clamp(geti(root, "cols", 8), 1, 24);
			rows = clamp(geti(root, "rows", 5), 1, 24);
			port = (uint16_t)geti(root, "port", 9080);
			pages.clear();
			if (json_t* pj = json_object_get(root, "pages")) {
				size_t k; json_t* v;
				json_array_foreach(pj, k, v) pages.push_back(json_string_value(v) ? json_string_value(v) : "Page");
			}
			if (pages.empty()) pages.push_back("Main");
			for (auto& c : ctl) c = Control();
			if (json_t* cj = json_object_get(root, "controls")) {
				size_t k; json_t* o;
				int idx = 0;
				json_array_foreach(cj, k, o) {
					if (idx >= MAX_CONTROLS) break;
					Control& c = ctl[idx];
					c.used = true;
					const char* t = json_string_value(json_object_get(o, "type"));
					c.type = CT_FADER;
					for (int ty = 0; ty < CT_COUNT; ++ty) if (t && std::string(t) == TYPE_IDS[ty]) c.type = ty;
					c.page = clamp(geti(o, "page", 0), 0, (int)pages.size() - 1);
					c.x = geti(o, "x", 0); c.y = geti(o, "y", 0); c.w = geti(o, "w", 1); c.h = geti(o, "h", 1);
					const char* l = json_string_value(json_object_get(o, "label"));
					c.label = l ? l : "";
					c.color = clamp(geti(o, "color", 0), 0, NUM_COLORS - 1);
					if (json_t* mj = json_object_get(o, "maps")) {
						size_t s; json_t* m;
						json_array_foreach(mj, s, m) {
							if (s > 1) break;
							int64_t mid = json_integer_value(json_object_get(m, "moduleId"));
							int pid = (int)json_integer_value(json_object_get(m, "paramId"));
							if (mid >= 0) maps.push_back({idx * 2 + (int)s, {mid, pid}});
						}
					}
					++idx;
				}
			}
			editPage = 0;
		}
		for (int i = 0; i < MAX_CONTROLS; ++i) if (ctl[i].used) setColor(i, ctl[i].color);
		for (auto& m : maps) APP->engine->updateParamHandle_NoLock(&handles[m.first], m.second.first, m.second.second, false);
	}

	void onReset(const ResetEvent& e) override {
		for (int h = 0; h < NUM_HANDLES; ++h) APP->engine->updateParamHandle_NoLock(&handles[h], -1, 0, true);
		std::lock_guard<std::mutex> lk(layoutMutex);
		for (auto& c : ctl) c = Control();
		pages = {"Main"};
		editPage = 0;
	}
};

// ==================================================================== editor UI

struct TextFieldAction : ui::TextField {
	std::function<void(const std::string&)> onText;
	void onChange(const ChangeEvent& e) override { if (onText) onText(text); }
	void onSelectKey(const SelectKeyEvent& e) override {
		if (e.action == GLFW_PRESS && (e.key == GLFW_KEY_ENTER || e.key == GLFW_KEY_KP_ENTER)) {
			ui::MenuOverlay* overlay = getAncestorOfType<ui::MenuOverlay>();
			if (overlay) overlay->requestDelete();
			e.consume(this);
			return;
		}
		ui::TextField::onSelectKey(e);
	}
};

static TextFieldAction* makeTextField(const std::string& value, std::function<void(const std::string&)> onText) {
	TextFieldAction* f = new TextFieldAction;
	f->box.size.x = 200;
	f->text = value;
	f->onText = onText;
	return f;
}

static void appendMapMenu(Menu* menu, TouchPanel* m, int h, const std::string& title) {
	const std::string name = m->mapName(h);
	menu->addChild(createMenuLabel(title + ": " + (name.empty() ? "not mapped" : name)));
	menu->addChild(createMenuItem(m->learning == h ? "  Learning… touch a control in Rack" : "  Learn (then touch any knob/button in Rack)", "",
		[=]() { m->startLearn(h); }));
	menu->addChild(createSubmenuItem("  Choose parameter", "", [=](Menu* sub) {
		std::vector<int64_t> ids = APP->engine->getModuleIds();
		for (int64_t id : ids) {
			Module* mod = APP->engine->getModule(id);
			if (!mod || mod == m || mod->paramQuantities.empty()) continue;
			std::string modName = mod->model ? mod->model->name : "Module";
			sub->addChild(createSubmenuItem(modName, "", [=](Menu* psub) {
				Module* mod2 = APP->engine->getModule(id);
				if (!mod2) return;
				for (int pid = 0; pid < (int)mod2->paramQuantities.size(); ++pid) {
					ParamQuantity* pq = mod2->paramQuantities[pid];
					if (!pq) continue;
					const bool cur = m->handles[h].moduleId == id && m->handles[h].paramId == pid;
					psub->addChild(createCheckMenuItem(pq->getLabel(), "", [=]() { return cur; }, [=]() { m->map(h, id, pid); }));
				}
			}));
		}
	}));
	if (!name.empty()) menu->addChild(createMenuItem("  Unmap", "", [=]() { m->unmap(h); }));
}

struct EditorCanvas : OpaqueWidget {
	TouchPanel* module = nullptr;
	int selected = -1;
	enum { DRAG_NONE, DRAG_MOVE, DRAG_RESIZE } drag = DRAG_NONE;
	Vec dragAccum;
	int startX = 0, startY = 0, startW = 0, startH = 0;
	Vec lastPress;
	static constexpr float HEADER = 20.f;

	// Preview layout when module is null (module browser)
	int cols() const { return module ? module->cols : 8; }
	int rows() const { return module ? module->rows : 5; }
	float screenAspect() const { return module ? (float)module->screenW / module->screenH : 800.f / 480.f; }

	math::Rect gridRect() const {
		const float aw = box.size.x - 8, ah = box.size.y - HEADER - 6;
		float w = aw, h = aw / screenAspect();
		if (h > ah) { h = ah; w = ah * screenAspect(); }
		return math::Rect(Vec((box.size.x - w) / 2, HEADER + 2 + (ah - h) / 2), Vec(w, h));
	}
	Vec cellSize() const { math::Rect g = gridRect(); return Vec(g.size.x / cols(), g.size.y / rows()); }
	math::Rect cellRect(const Control& c) const {
		math::Rect g = gridRect();
		Vec cs = cellSize();
		return math::Rect(g.pos.plus(Vec(c.x * cs.x, c.y * cs.y)), Vec(c.w * cs.x, c.h * cs.y)).grow(Vec(-2, -2));
	}
	bool cellAt(Vec p, int& cx, int& cy) const {
		math::Rect g = gridRect();
		if (!g.contains(p)) return false;
		Vec cs = cellSize();
		cx = clamp((int)((p.x - g.pos.x) / cs.x), 0, cols() - 1);
		cy = clamp((int)((p.y - g.pos.y) / cs.y), 0, rows() - 1);
		return true;
	}
	int hit(Vec p) const {
		if (!module) return -1;
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			const Control& c = module->ctl[i];
			if (c.used && c.page == module->editPage && cellRect(c).contains(p)) return i;
		}
		return -1;
	}

	std::shared_ptr<window::Font> font() {
		return APP->window->loadFont(asset::system("res/fonts/DejaVuSans.ttf"));
	}

	void text(NVGcontext* vg, float x, float y, float size, NVGcolor col, int align, const std::string& s, float maxW = 0) {
		nvgFontSize(vg, size);
		nvgFillColor(vg, col);
		nvgTextAlign(vg, align);
		std::string t = s, base = s;
		if (maxW > 0) {
			float b[4];
			while (!base.empty() && nvgTextBounds(vg, 0, 0, t.c_str(), NULL, b) > maxW) {
				base.pop_back();
				while (!base.empty() && ((unsigned char)base.back() & 0xC0) == 0x80) base.pop_back(); // UTF-8 continuation bytes
				if (!base.empty() && (unsigned char)base.back() >= 0xC0) base.pop_back();             // UTF-8 lead byte
				t = base + "…";
			}
		}
		nvgText(vg, x, y, t.c_str(), NULL);
	}

	void draw(const DrawArgs& args) override {
		NVGcontext* vg = args.vg;
		auto f = font();
		if (!f || f->handle < 0) return;
		nvgFontFaceId(vg, f->handle);

		// background
		nvgBeginPath(vg);
		nvgRoundedRect(vg, 0, 0, box.size.x, box.size.y, 4);
		nvgFillColor(vg, nvgRGB(0x11, 0x13, 0x17));
		nvgFill(vg);

		// header: ◀ ▶ page name … status
		const int np = module ? (int)module->pages.size() : 1;
		const int ep = module ? module->editPage : 0;
		text(vg, 9, HEADER / 2 + 1, 12, nvgRGB(0xdd, 0xe3, 0xee), NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE, "◀");
		text(vg, 27, HEADER / 2 + 1, 12, nvgRGB(0xdd, 0xe3, 0xee), NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE, "▶");
		std::string pname = module ? module->pages[ep] : "Main";
		text(vg, 40, HEADER / 2 + 1, 11, nvgRGB(0xff, 0xff, 0xff), NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE,
			pname + "  (" + std::to_string(ep + 1) + "/" + std::to_string(np) + ")", box.size.x * 0.45f);
		std::string status = "Touch Panel";
		NVGcolor statusCol = nvgRGB(0x8a, 0x93, 0xa3);
		if (module) {
			if (module->server.listenFailed) { status = "port " + std::to_string(module->port) + " in use!"; statusCol = nvgRGB(0xff, 0x55, 0x55); }
			else {
				const int n = module->server.clientCount;
				status = ":" + std::to_string(module->port) + "  ·  " + std::to_string(n) + (n == 1 ? " screen" : " screens");
				if (n > 0) statusCol = nvgRGB(0x4c, 0xd9, 0x7b);
			}
			if (module->learning >= 0) { status = "Touch a control in Rack to map it…"; statusCol = nvgRGB(0xff, 0xd0, 0x40); }
		}
		text(vg, box.size.x - 6, HEADER / 2 + 1, 10, statusCol, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE, status);

		// grid
		math::Rect g = gridRect();
		Vec cs = cellSize();
		nvgBeginPath(vg);
		nvgRect(vg, g.pos.x, g.pos.y, g.size.x, g.size.y);
		nvgFillColor(vg, nvgRGB(0x17, 0x1a, 0x20));
		nvgFill(vg);
		nvgBeginPath(vg);
		for (int x = 0; x <= cols(); ++x) { nvgMoveTo(vg, g.pos.x + x * cs.x, g.pos.y); nvgLineTo(vg, g.pos.x + x * cs.x, g.pos.y + g.size.y); }
		for (int y = 0; y <= rows(); ++y) { nvgMoveTo(vg, g.pos.x, g.pos.y + y * cs.y); nvgLineTo(vg, g.pos.x + g.size.x, g.pos.y + y * cs.y); }
		nvgStrokeColor(vg, nvgRGB(0x26, 0x2b, 0x35));
		nvgStrokeWidth(vg, 1);
		nvgStroke(vg);

		if (!module) {
			text(vg, g.pos.x + g.size.x / 2, g.pos.y + g.size.y / 2, 12, nvgRGB(0x8a, 0x93, 0xa3), NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE, "Touch screen layout editor");
			return;
		}

		bool any = false;
		const bool blink = std::fmod(system::getTime(), 0.6) < 0.3;
		for (int i = 0; i < MAX_CONTROLS; ++i) {
			const Control& c = module->ctl[i];
			if (!c.used || c.page != module->editPage) continue;
			any = true;
			math::Rect r = cellRect(c);
			const uint32_t col = COLORS[c.color].rgb;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, r.pos.x, r.pos.y, r.size.x, r.size.y, 4);
			nvgFillColor(vg, nvgRGB(0x1f, 0x24, 0x2c));
			nvgFill(vg);

			// value preview
			const float v0 = module->uiValue[2 * i], v1 = module->uiValue[2 * i + 1];
			nvgSave(vg);
			nvgIntersectScissor(vg, r.pos.x, r.pos.y, r.size.x, r.size.y);
			nvgFillColor(vg, rgb(col, 0.75f));
			if (v0 >= 0) {
				nvgBeginPath(vg);
				if (c.type == CT_FADER) {
					if (r.size.y >= r.size.x) nvgRect(vg, r.pos.x, r.pos.y + r.size.y * (1 - v0), r.size.x, r.size.y * v0);
					else nvgRect(vg, r.pos.x, r.pos.y, r.size.x * v0, r.size.y);
				}
				else if (c.type == CT_KNOB) {
					const float rad = std::min(r.size.x, r.size.y) * 0.3f;
					const Vec ctr = r.getCenter();
					nvgArc(vg, ctr.x, ctr.y, rad, M_PI * 0.75f, M_PI * (0.75f + 1.5f * v0), NVG_CW);
					nvgStrokeColor(vg, rgb(col));
					nvgStrokeWidth(vg, 3);
					nvgStroke(vg);
					nvgBeginPath(vg);
				}
				else if (c.type == CT_BUTTON || c.type == CT_TOGGLE) {
					if (v0 >= 0.5f) nvgRect(vg, r.pos.x, r.pos.y, r.size.x, r.size.y);
				}
				else if (c.type == CT_XY) {
					const float y = v1 >= 0 ? v1 : 0.5f;
					nvgCircle(vg, r.pos.x + r.size.x * v0, r.pos.y + r.size.y * (1 - y), 4);
				}
				nvgFill(vg);
			}
			nvgRestore(vg);

			// border
			const bool learningHere = module->learning == 2 * i || module->learning == 2 * i + 1;
			nvgBeginPath(vg);
			nvgRoundedRect(vg, r.pos.x + 0.5f, r.pos.y + 0.5f, r.size.x - 1, r.size.y - 1, 4);
			nvgStrokeColor(vg, learningHere ? (blink ? nvgRGB(0xff, 0xd0, 0x40) : rgb(col)) : (i == selected ? nvgRGB(0xff, 0xff, 0xff) : rgb(col)));
			nvgStrokeWidth(vg, i == selected || learningHere ? 2 : 1);
			nvgStroke(vg);

			// labels
			const std::string label = c.label.empty() ? module->paramShortName(2 * i) : c.label;
			text(vg, r.pos.x + 4, r.pos.y + 9, 9, nvgRGB(0xff, 0xff, 0xff), NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE,
				label.empty() ? TYPE_NAMES[c.type] : label, r.size.x - 8);
			std::string mapped = module->mapName(2 * i);
			if (c.type == CT_XY) {
				const std::string y = module->mapName(2 * i + 1);
				mapped = (mapped.empty() ? "–" : module->paramShortName(2 * i)) + " / " + (y.empty() ? "–" : module->paramShortName(2 * i + 1));
			}
			if (r.size.y > 26)
				text(vg, r.pos.x + 4, r.pos.y + r.size.y - 7, 7.5f, mapped.empty() ? nvgRGB(0xff, 0x8a, 0x5c) : nvgRGB(0xa8, 0xb0, 0xbd),
					NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE, mapped.empty() ? "not mapped" : mapped, r.size.x - 12);

			// resize grip
			if (i == selected) {
				nvgBeginPath(vg);
				nvgMoveTo(vg, r.pos.x + r.size.x - 2, r.pos.y + r.size.y - 10);
				nvgLineTo(vg, r.pos.x + r.size.x - 2, r.pos.y + r.size.y - 2);
				nvgLineTo(vg, r.pos.x + r.size.x - 10, r.pos.y + r.size.y - 2);
				nvgClosePath(vg);
				nvgFillColor(vg, nvgRGB(0xff, 0xff, 0xff));
				nvgFill(vg);
			}
		}
		if (!any)
			text(vg, g.pos.x + g.size.x / 2, g.pos.y + g.size.y / 2, 11, nvgRGB(0x8a, 0x93, 0xa3), NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE,
				"Right-click or double-click the grid to add a control");
	}

	void onButton(const ButtonEvent& e) override {
		if (!module || e.action != GLFW_PRESS) return;
		lastPress = e.pos;
		if (e.pos.y < HEADER) {
			if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.pos.x < 18) module->editPage = (module->editPage + (int)module->pages.size() - 1) % module->pages.size();
			else if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.pos.x < 36) module->editPage = (module->editPage + 1) % module->pages.size();
			else pageMenu();
			selected = -1;
			e.consume(this);
			return;
		}
		const int i = hit(e.pos);
		if (e.button == GLFW_MOUSE_BUTTON_LEFT) {
			selected = i;
			drag = DRAG_NONE;
			if (i >= 0) {
				math::Rect r = cellRect(module->ctl[i]);
				const bool corner = e.pos.x > r.pos.x + r.size.x - 12 && e.pos.y > r.pos.y + r.size.y - 12;
				drag = corner ? DRAG_RESIZE : DRAG_MOVE;
			}
			e.consume(this);
		}
		else if (e.button == GLFW_MOUSE_BUTTON_RIGHT) {
			selected = i;
			if (i >= 0) controlMenu(i);
			else {
				int cx = 0, cy = 0;
				if (cellAt(e.pos, cx, cy)) addMenu(cx, cy);
			}
			e.consume(this);
		}
	}

	void onDoubleClick(const DoubleClickEvent& e) override {
		if (!module) return;
		int cx, cy;
		if (hit(lastPress) < 0 && cellAt(lastPress, cx, cy)) {
			selected = module->addControl(CT_FADER, module->editPage, cx, cy);
			e.consume(this);
		}
	}

	void onDragStart(const DragStartEvent& e) override {
		if (!module || selected < 0 || e.button != GLFW_MOUSE_BUTTON_LEFT) return;
		const Control& c = module->ctl[selected];
		startX = c.x; startY = c.y; startW = c.w; startH = c.h;
		dragAccum = Vec();
	}

	void onDragMove(const DragMoveEvent& e) override {
		if (!module || selected < 0 || drag == DRAG_NONE) return;
		dragAccum = dragAccum.plus(e.mouseDelta.div(getAbsoluteZoom()));
		Vec cs = cellSize();
		const int dx = (int)std::round(dragAccum.x / cs.x), dy = (int)std::round(dragAccum.y / cs.y);
		Control& c = module->ctl[selected];
		std::lock_guard<std::mutex> lk(module->layoutMutex);
		if (drag == DRAG_MOVE) {
			// Try the full move, then each axis alone so it slides along obstacles.
			const int tx[3] = {startX + dx, startX + dx, c.x}, ty[3] = {startY + dy, c.y, startY + dy};
			for (int k = 0; k < 3; ++k)
				if (module->fits(selected, c.page, tx[k], ty[k], c.w, c.h)) { c.x = tx[k]; c.y = ty[k]; break; }
		}
		else {
			const int tw = std::max(1, startW + dx), th = std::max(1, startH + dy);
			const int ws[3] = {tw, tw, c.w}, hs[3] = {th, c.h, th};
			for (int k = 0; k < 3; ++k)
				if (module->fits(selected, c.page, c.x, c.y, ws[k], hs[k])) { c.w = ws[k]; c.h = hs[k]; break; }
		}
	}

	void onDragEnd(const DragEndEvent& e) override { drag = DRAG_NONE; }

	void onHoverKey(const HoverKeyEvent& e) override {
		if (module && selected >= 0 && e.action == GLFW_PRESS && (e.key == GLFW_KEY_DELETE || e.key == GLFW_KEY_BACKSPACE)) {
			module->removeControl(selected);
			selected = -1;
			e.consume(this);
			return;
		}
		OpaqueWidget::onHoverKey(e);
	}

	// ---------------------------------------------------------------- menus
	void addMenu(int cx, int cy) {
		TouchPanel* m = module;
		Menu* menu = createMenu();
		menu->addChild(createMenuLabel("Add control here"));
		for (int t = 0; t < CT_COUNT; ++t)
			menu->addChild(createMenuItem(TYPE_NAMES[t], "", [=]() { selected = m->addControl(t, m->editPage, cx, cy); }));
	}

	void controlMenu(int i) {
		TouchPanel* m = module;
		Menu* menu = createMenu();
		Control& c = m->ctl[i];
		menu->addChild(createMenuLabel(std::string(TYPE_NAMES[c.type]) + " – label (blank = parameter name):"));
		menu->addChild(makeTextField(c.label, [=](const std::string& s) { std::lock_guard<std::mutex> lk(m->layoutMutex); m->ctl[i].label = s; }));
		menu->addChild(new MenuSeparator);
		if (c.type == CT_XY) {
			appendMapMenu(menu, m, 2 * i, "X axis");
			appendMapMenu(menu, m, 2 * i + 1, "Y axis");
		}
		else appendMapMenu(menu, m, 2 * i, "Controls");
		menu->addChild(new MenuSeparator);
		menu->addChild(createSubmenuItem("Type", TYPE_NAMES[c.type], [=](Menu* sub) {
			for (int t = 0; t < CT_COUNT; ++t)
				sub->addChild(createCheckMenuItem(TYPE_NAMES[t], "", [=]() { return m->ctl[i].type == t; }, [=]() { m->setType(i, t); }));
		}));
		menu->addChild(createSubmenuItem("Color", COLORS[c.color].name, [=](Menu* sub) {
			for (int k = 0; k < NUM_COLORS; ++k)
				sub->addChild(createCheckMenuItem(COLORS[k].name, "", [=]() { return m->ctl[i].color == k; }, [=]() { m->setColor(i, k); }));
		}));
		if (m->pages.size() > 1)
			menu->addChild(createSubmenuItem("Move to page", "", [=](Menu* sub) {
				for (int p = 0; p < (int)m->pages.size(); ++p)
					sub->addChild(createCheckMenuItem(m->pages[p], "", [=]() { return m->ctl[i].page == p; }, [=]() {
						Control& k = m->ctl[i];
						int w = k.w, h = k.h, x, y;
						if (k.page == p || !m->findFree(p, w, h, x, y, k.x, k.y)) return;
						std::lock_guard<std::mutex> lk(m->layoutMutex);
						k.page = p; k.x = x; k.y = y; k.w = w; k.h = h;
					}));
			}));
		menu->addChild(createMenuItem("Duplicate", "", [=]() { selected = m->duplicateControl(i); }));
		menu->addChild(createMenuItem("Delete", "Del", [=]() { m->removeControl(i); selected = -1; }));
	}

	void pageMenu() {
		TouchPanel* m = module;
		Menu* menu = createMenu();
		menu->addChild(createMenuLabel("Pages"));
		for (int p = 0; p < (int)m->pages.size(); ++p)
			menu->addChild(createCheckMenuItem(m->pages[p], "", [=]() { return m->editPage == p; }, [=]() { m->editPage = p; }));
		menu->addChild(new MenuSeparator);
		const int ep = m->editPage;
		menu->addChild(createMenuLabel("Rename this page:"));
		menu->addChild(makeTextField(m->pages[ep], [=](const std::string& s) {
			std::lock_guard<std::mutex> lk(m->layoutMutex);
			if (ep < (int)m->pages.size()) m->pages[ep] = s;
		}));
		menu->addChild(createMenuItem("Add page", "", [=]() { m->addPage(); }));
		menu->addChild(createMenuItem("Move page left", "", [=]() { m->movePage(ep, -1); }, ep == 0));
		menu->addChild(createMenuItem("Move page right", "", [=]() { m->movePage(ep, 1); }, ep >= (int)m->pages.size() - 1));
		menu->addChild(createMenuItem("Delete this page and its controls", "", [=]() { m->deletePage(ep); }, m->pages.size() <= 1));
	}
};

struct TouchPanelWidget : ModuleWidget {
	EditorCanvas* canvas;

	TouchPanelWidget(TouchPanel* module) {
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/TouchPanel.svg")));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		const float wmm = box.size.x / mm2px(1.f);
		addChild(new PanelLabel(Vec(wmm / 2, 7.5f), "TOUCH PANEL", 10.f));

		canvas = createWidget<EditorCanvas>(mm2px(Vec(3.5f, 12.f)));
		canvas->box.size = mm2px(Vec(wmm - 7.f, 105.f));
		canvas->module = module;
		addChild(canvas);

		addChild(new PanelLabel(Vec(wmm / 2, 120.5f),
			"Double/right-click grid: add  ·  drag: move  ·  drag corner: resize  ·  right-click control: map & edit  ·  Del: remove", 6.f,
			nvgRGB(0x8a, 0x93, 0xa3)));
	}

	void step() override {
		ModuleWidget::step();
		if (module) static_cast<TouchPanel*>(module)->uiStep();
	}

	void appendContextMenu(Menu* menu) override {
		TouchPanel* m = static_cast<TouchPanel*>(module);
		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Touch screen address"));
		menu->addChild(createMenuLabel("  http://localhost:" + std::to_string(m->port) + "  (on the Pi)"));
		for (const std::string& a : localAddresses()) {
			const std::string ip = a.substr(0, a.find(' '));
			menu->addChild(createMenuLabel("  http://" + ip + ":" + std::to_string(m->port) + a.substr(a.find(' '))));
		}
		menu->addChild(createSubmenuItem("Server port", std::to_string(m->port), [=](Menu* sub) {
			for (uint16_t p : PORTS)
				sub->addChild(createCheckMenuItem(std::to_string(p), "", [=]() { return m->port == p; }, [=]() { m->port = p; }));
		}));

		menu->addChild(new MenuSeparator);
		menu->addChild(createMenuLabel("Layout"));
		menu->addChild(createSubmenuItem("Screen", std::to_string(m->screenW) + "×" + std::to_string(m->screenH), [=](Menu* sub) {
			for (const ScreenPreset& s : SCREENS) {
				const int w = s.w, h = s.h;
				sub->addChild(createCheckMenuItem(s.name, "", [=]() { return m->screenW == w && m->screenH == h; }, [=]() {
					const bool rotate = (w > h) != (m->screenW > m->screenH);
					m->screenW = w; m->screenH = h;
					if (rotate) m->setGrid(m->rows, m->cols); // keep cells roughly square after rotating
				}));
			}
		}));
		menu->addChild(createSubmenuItem("Grid columns", std::to_string(m->cols), [=](Menu* sub) {
			for (int c = 2; c <= 16; ++c)
				sub->addChild(createCheckMenuItem(std::to_string(c), "", [=]() { return m->cols == c; }, [=]() { m->setGrid(c, m->rows); }));
		}));
		menu->addChild(createSubmenuItem("Grid rows", std::to_string(m->rows), [=](Menu* sub) {
			for (int r = 2; r <= 16; ++r)
				sub->addChild(createCheckMenuItem(std::to_string(r), "", [=]() { return m->rows == r; }, [=]() { m->setGrid(m->cols, r); }));
		}));
		menu->addChild(createSubmenuItem("Add control to this page", "", [=](Menu* sub) {
			for (int t = 0; t < CT_COUNT; ++t)
				sub->addChild(createMenuItem(TYPE_NAMES[t], "", [=]() { canvas->selected = m->addControl(t, m->editPage); }));
		}));
		menu->addChild(createMenuItem("Add page", "", [=]() { m->addPage(); }));
		menu->addChild(createMenuItem("Clear entire layout", "", [=]() { m->clearAll(); canvas->selected = -1; }));
	}
};

Model* modelTouchPanel = createModel<TouchPanel, TouchPanelWidget>("TouchPanel");

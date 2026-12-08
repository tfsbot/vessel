// RackBridge Send window: which Vessel, stream, return audio, and the patch's Touch Panel.
//
// The touch area draws the same controls as the Pi's touch page (vcv-receiver/res/touch.html).
// Moving a control here goes through Live like any plugin knob (editParameter + setParameterValue),
// so it records into automation; the plugin then sends it to Rack.

#include "DistrhoUI.hpp"
#include "RackBridgeSendPlugin.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

START_NAMESPACE_DISTRHO

namespace {

const Color C_BG(17, 19, 23), C_PANEL(27, 31, 38), C_LINE(42, 48, 59), C_TEXT(230, 233, 239), C_MUTED(138, 147, 163);
const Color C_TAB_ON(43, 58, 85), C_TAB_ON_LINE(71, 96, 140), C_GREEN(46, 204, 113), C_AMBER(240, 173, 78), C_RED(231, 76, 60);

constexpr float kPi = 3.14159265358979f;

Color rgb(uint32_t c, float a = 1.f) { return Color(int((c >> 16) & 255), int((c >> 8) & 255), int(c & 255), a); }

struct Box {
    float x, y, w, h;
    Box(float x_ = 0, float y_ = 0, float w_ = 0, float h_ = 0) : x(x_), y(y_), w(w_), h(h_) {}
    bool contains(double px, double py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Drop the last UTF-8 character
void popUtf8(std::string& s) {
    while (!s.empty()) {
        const unsigned char c = (unsigned char)s.back();
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;
    }
}

} // namespace

class RackBridgeSendUI : public UI {
public:
    RackBridgeSendUI() : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT) {
        loadSharedResources();
        const double sf = getScaleFactor();
        u = (float)sf;
        if (sf != 1.0) {
            setGeometryConstraints(uint(520 * sf), uint(340 * sf), false);
            setSize(uint(DISTRHO_UI_DEFAULT_WIDTH * sf), uint(DISTRHO_UI_DEFAULT_HEIGHT * sf));
        }
        else {
            setGeometryConstraints(520, 340, false);
        }
        refresh();
    }

    ~RackBridgeSendUI() override {
        // Closing the window mid-drag mustn't leave a control deaf to Live
        RackBridgeSend* p = plugin();
        if (!p) return;
        for (auto& d : drag) if (d.param >= 0) p->windowEdit(d.param - P_TOUCH0, false);
        for (auto& s : settle) { p->windowValue(s.first, s.second); p->windowEdit(s.first, false); }
    }

protected:
    // ---- From the plugin ------------------------------------------------------------------
    void parameterChanged(uint32_t index, float value) override {
        if (index == P_STREAM) stream = (int)std::lround(value);
        else if (index == P_RET_DELAY) retDelay = (int)std::lround(value);
        else if (index == P_RET_ACTIVE) retActive = value > 0.5f;
        else if (index == P_IP1 || index == P_IP2 || index == P_IP3 || index == P_IP4) manual[index - P_IP1] = (int)std::lround(value);
        repaint();
    }

    void stateChanged(const char*, const char*) override { repaint(); }

    void uiIdle() override {
        const double now = touchNow();
        if (releaseAt > 0 && now >= releaseAt) { releaseAt = 0; finishButton(); }
        if (settleAt > 0 && now >= settleAt) {
            settleAt = 0;
            if (RackBridgeSend* p = plugin()) {
                for (auto& s : settle) {
                    p->windowValue(s.first, s.second);
                    if (!dragging(P_TOUCH0 + s.first)) p->windowEdit(s.first, false);
                }
            }
            settle.clear();
        }
        if (now - lastRefresh < 1.0 / 30.0) return;
        lastRefresh = now;
        refresh();
        repaint();
    }

    // ---- Drawing --------------------------------------------------------------------------
    void onNanoDisplay() override {
        const float W = (float)getWidth(), H = (float)getHeight();
        beginPath(); rect(0, 0, W, H); fillColor(C_BG); fill();
        fontFace(NANOVG_DEJAVU_SANS_TTF);

        drawTopBar(W);
        drawTouchArea(W, H);
        if (menuOpen) drawMenu();
    }

private:
    RackBridgeSend* plugin() const { return static_cast<RackBridgeSend*>(getPluginInstancePointer()); }

    void refresh() {
        RackBridgeSend* p = plugin();
        if (!p) return;
        status = p->status();
        vessels = p->vesselList();
        p->touch().snapshot(layout, texts);
        for (int h = 0; h < TOUCH_HANDLES; ++h) {
            vals[h] = p->touchValue(h);
            known[h] = p->touch().isKnown(h);
        }
        for (auto& d : drag) if (d.param >= 0) vals[d.param - P_TOUCH0] = d.value; // what the mouse is doing wins
        if (page >= (int)layout.pages.size()) page = 0;
    }

    float value(int h) const { return h >= 0 && h < TOUCH_HANDLES ? vals[h] : 0.f; }
    std::string textOf(int h) const { return h >= 0 && h < (int)texts.size() ? texts[h] : std::string(); }

    // Parameter for side s of a control: its Rack handle (always 2*slot+s in Rack)
    static int handleOf(const TouchControl& c, int s) { return c.handles[s] >= 0 ? c.handles[s] : 2 * c.slot + s; }

    void label(float x, float y, float maxW, const std::string& s, int align) {
        std::string t = s;
        DGL_NAMESPACE::Rectangle<float> b;
        textBounds(0, 0, t.c_str(), nullptr, b);
        if (b.getWidth() > maxW) {
            while (!t.empty()) {
                popUtf8(t);
                const std::string e = t + "\xe2\x80\xa6";
                textBounds(0, 0, e.c_str(), nullptr, b);
                if (b.getWidth() <= maxW) { t = e; break; }
            }
        }
        textAlign(align);
        text(x, y, t.c_str(), nullptr);
    }

    void pill(const Box& b, const Color& bg, const Color& line, float r) {
        beginPath(); roundedRect(b.x, b.y, b.w, b.h, r); fillColor(bg); fill();
        strokeColor(line); strokeWidth(1); stroke();
    }

    void dot(float x, float y, float r, const Color& c) { beginPath(); circle(x, y, r); fillColor(c); fill(); }

    // ---- Top bar: Vessel menu, stream, return audio ---------------------------------------
    std::string vesselText(Color& light) const {
        if (status.manual) {
            light = status.linked ? C_GREEN : C_RED;
            return "Manual IP " + ipString(manualIp()) + (status.found ? "  " + status.name : status.linked ? "" : "  (not answering)");
        }
        if (status.found) {
            light = status.linked ? C_GREEN : C_AMBER;
            return status.name + "  " + ipString(status.ip);
        }
        light = C_RED;
        if (!status.chosen.empty()) return status.chosen + ": not found";
        if (status.searching) return "Looking for Vessels\xe2\x80\xa6";
        if (vessels.empty()) return "No Vessel found";
        return "Choose a Vessel\xe2\x80\xa6";
    }

    void drawTopBar(float W) {
        const float bh = 30 * u, y = 8 * u;
        fontSize(13 * u);

        // Vessel menu
        Color light;
        const std::string vt = vesselText(light);
        vesselBox = {8 * u, y, std::min(300 * u, W * 0.36f), bh};
        pill(vesselBox, menuOpen ? C_TAB_ON : C_PANEL, menuOpen ? C_TAB_ON_LINE : C_LINE, 6 * u);
        dot(vesselBox.x + 13 * u, y + bh / 2, 5 * u, light);
        fillColor(C_TEXT);
        label(vesselBox.x + 25 * u, y + bh / 2, vesselBox.w - 48 * u, vt, ALIGN_LEFT | ALIGN_MIDDLE);
        fillColor(C_MUTED);
        textAlign(ALIGN_RIGHT | ALIGN_MIDDLE);
        text(vesselBox.x + vesselBox.w - 10 * u, y + bh / 2, "\xe2\x96\xbe", nullptr);

        // Stream and return delay steppers
        float x = vesselBox.x + vesselBox.w + 14 * u;
        x = stepper(x, y, bh, "Stream", std::to_string(stream), streamMinus, streamPlus);
        x = stepper(x + 14 * u, y, bh, "Return delay", std::to_string(retDelay) + " ms", delayMinus, delayPlus);

        // Return audio light
        x += 14 * u;
        if (x + 90 * u < W) {
            dot(x + 5 * u, y + bh / 2, 5 * u, retActive ? C_GREEN : C_LINE);
            fillColor(retActive ? C_TEXT : C_MUTED);
            textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
            text(x + 15 * u, y + bh / 2, retActive ? "Return playing" : "No return audio", nullptr);
        }
    }

    float stepper(float x, float y, float bh, const char* name, const std::string& v, Box& minus, Box& plus) {
        fillColor(C_MUTED);
        textAlign(ALIGN_LEFT | ALIGN_MIDDLE);
        const float tw = text(x, y + bh / 2, name, nullptr) - x;
        x += tw + 6 * u;
        minus = {x, y, bh, bh};
        pill(minus, C_PANEL, C_LINE, 6 * u);
        fillColor(C_TEXT);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        text(minus.x + bh / 2, y + bh / 2, "\xe2\x88\x92", nullptr);
        Box mid{x + bh + 4 * u, y, 46 * u, bh};
        text(mid.x + mid.w / 2, y + bh / 2, v.c_str(), nullptr);
        plus = {mid.x + mid.w + 4 * u, y, bh, bh};
        pill(plus, C_PANEL, C_LINE, 6 * u);
        fillColor(C_TEXT);
        text(plus.x + bh / 2, y + bh / 2, "+", nullptr);
        return plus.x + bh;
    }

    uint32_t manualIp() const { return (uint32_t(manual[0]) << 24) | (uint32_t(manual[1]) << 16) | (uint32_t(manual[2]) << 8) | uint32_t(manual[3]); }

    // ---- Vessel menu -------------------------------------------------------------------------
    struct MenuItem {
        std::string text, key;
        bool on, enabled;
        MenuItem(const std::string& t = "", const std::string& k = "", bool o = false, bool e = true) : text(t), key(k), on(o), enabled(e) {}
    };

    std::vector<MenuItem> menuItems() const {
        std::vector<MenuItem> items;
        if (status.manual) {
            items.push_back({"A Manual IP is set: clear Manual IP 1\xe2\x80\x93" "4 to choose here", "", false, false});
            return items;
        }
        bool chosenListed = false;
        for (auto& v : vessels) {
            MenuItem m;
            m.text = v.name + "  " + ipString(v.ip) + (v.touchPort ? "" : "  (no Touch Panel)");
            m.key = RackBridgeSend::vesselKey(v.name, v.ip);
            m.on = v.name == status.chosen && v.ip == status.chosenIp;
            chosenListed |= m.on;
            items.push_back(m);
        }
        if (!status.chosen.empty() && !chosenListed)
            items.push_back({status.chosen + "  " + (status.chosenIp ? ipString(status.chosenIp) + "  " : "") + "(not found)", "", true, false});
        if (items.empty())
            items.push_back({"No Vessel answered on stream " + std::to_string(stream) + ": is a RackBridge Receiver in its patch?", "", false, false});
        return items;
    }

    void drawMenu() {
        const std::vector<MenuItem> items = menuItems();
        const float ih = 28 * u;
        menuBox = Box(vesselBox.x, vesselBox.y + vesselBox.h + 4 * u, std::max(vesselBox.w, 380 * u), ih * items.size() + 8 * u);
        beginPath(); roundedRect(menuBox.x, menuBox.y, menuBox.w, menuBox.h, 6 * u);
        fillColor(Color(32, 37, 46)); fill(); strokeColor(C_TAB_ON_LINE); strokeWidth(1); stroke();
        fontSize(13 * u);
        for (size_t i = 0; i < items.size(); ++i) {
            const float y = menuBox.y + 4 * u + ih * i;
            if (items[i].enabled && hoverItem == (int)i) { beginPath(); rect(menuBox.x + 2, y, menuBox.w - 4, ih); fillColor(C_TAB_ON); fill(); }
            fillColor(items[i].enabled ? C_TEXT : C_MUTED);
            if (items[i].on) { textAlign(ALIGN_LEFT | ALIGN_MIDDLE); text(menuBox.x + 10 * u, y + ih / 2, "\xe2\x9c\x93", nullptr); }
            label(menuBox.x + 28 * u, y + ih / 2, menuBox.w - 36 * u, items[i].text, ALIGN_LEFT | ALIGN_MIDDLE);
        }
    }

    int menuItemAt(double x, double y) const {
        if (!menuBox.contains(x, y)) return -1;
        const int i = int((y - menuBox.y - 4 * u) / (28 * u));
        return i >= 0 && i < (int)menuItems().size() ? i : -1;
    }

    // ---- Touch area --------------------------------------------------------------------------
    void message(const Box& area, const std::string& title, const std::string& detail) {
        fillColor(C_TEXT);
        fontSize(17 * u);
        textAlign(ALIGN_CENTER | ALIGN_MIDDLE);
        text(area.x + area.w / 2, area.y + area.h / 2 - 16 * u, title.c_str(), nullptr);
        fillColor(C_MUTED);
        fontSize(13 * u);
        textAlign(ALIGN_CENTER | ALIGN_TOP);
        const float bw = std::min(area.w - 40 * u, 520 * u);
        textBox(area.x + (area.w - bw) / 2, area.y + area.h / 2 + 2 * u, bw, detail.c_str(), nullptr);
    }

    void drawTouchArea(float W, float H) {
        const float g = 6 * u;
        Box area{g + 2 * u, 46 * u + g, W - 2 * g - 4 * u, H - 46 * u - 2 * g - 2 * u};
        tabBoxes.clear();
        ctlBoxes.clear();

        const std::string who = status.name.empty() ? "the Vessel" : status.name;
        if (!status.found) {
            if (status.searching) message(area, "Looking for Vessels\xe2\x80\xa6", "Asking the network which Vessels have a RackBridge Receiver on stream " + std::to_string(stream) + ".");
            else if (status.manual) message(area, "Waiting for " + ipString(manualIp()), "Nothing answered at the Manual IP on stream " + std::to_string(stream) + ". Check the address, and that the patch has a RackBridge Receiver on this stream.");
            else if (!status.chosen.empty()) message(area, status.chosen + " isn't answering", "It may be off, on another network, or its patch has no RackBridge Receiver on stream " + std::to_string(stream) + ". Choose another Vessel from the menu above.");
            else if (vessels.empty()) message(area, "Looking for a Vessel\xe2\x80\xa6", "The Vessel must be on the same network as this computer, with a RackBridge Receiver module in its patch set to stream " + std::to_string(stream) + ".");
            else message(area, "Choose a Vessel", "More than one Vessel answered. Pick the one this track plays from the menu above.");
            return;
        }
        if (status.touchPort == 0) {
            message(area, who + "'s patch has no Touch Panel", "Add the Touch Panel module to the patch in VCV Rack (over VNC) and its controls appear here, as automatable \"Touch\" parameters in Live.");
            return;
        }
        if (!status.touchConnected && status.touchFailed) {
            const std::string port = std::to_string(status.touchPort);
            message(area, "No Touch Panel on " + who,
                status.touchPortGuessed
                    ? "Nothing answered on port " + port + ". Add the Touch Panel module to the patch in VCV Rack (over VNC). " + who + " runs a RackBridge older than 2.2, which doesn't say where its Touch Panel is, so this assumes the default port."
                    : "Nothing answered on port " + port + ". Is VCV Rack still starting?");
            return;
        }
        if (!status.touchConnected) {
            message(area, "Connecting to the Touch Panel\xe2\x80\xa6", "Port " + std::to_string(status.touchPort) + " on " + who + ".");
            return;
        }

        // Page tabs along the bottom, like the Pi's screen
        if (layout.pages.size() > 1) {
            const float th = 32 * u;
            const float tw = (area.w + g) / layout.pages.size();
            fontSize(13 * u);
            for (size_t i = 0; i < layout.pages.size(); ++i) {
                Box b{area.x + tw * i, area.y + area.h - th, tw - g, th};
                tabBoxes.push_back(b);
                const bool on = (int)i == page;
                pill(b, on ? C_TAB_ON : C_PANEL, on ? C_TAB_ON_LINE : C_LINE, 7 * u);
                fillColor(on ? C_TEXT : C_MUTED);
                label(b.x + b.w / 2, b.y + th / 2, b.w - 12 * u, layout.pages[i], ALIGN_CENTER | ALIGN_MIDDLE);
            }
            area.h -= th + g;
        }

        bool any = false;
        const float cw = (area.w + g) / layout.cols, ch = (area.h + g) / layout.rows;
        for (size_t i = 0; i < layout.controls.size(); ++i) {
            const TouchControl& c = layout.controls[i];
            if (c.page != page) continue;
            any = true;
            Box b{area.x + c.x * cw, area.y + c.y * ch, c.w * cw - g, c.h * ch - g};
            ctlBoxes.push_back(CtlBox(b, (int)i));
            drawControl(c, b);
        }
        if (!any) message(area, "This page is empty", "Add controls in the Touch Panel module in VCV Rack (right-click its editor).");
    }

    bool dragging(int param) const { for (auto& d : drag) if (d.param == param) return true; return false; }

    void drawControl(const TouchControl& c, const Box& b) {
        const float r = 9 * u;
        const Color col = rgb(c.color);
        const int h0 = handleOf(c, 0), h1 = handleOf(c, 1);
        const bool mapped = c.handles[0] >= 0 || c.handles[1] >= 0;
        const bool active = dragging(P_TOUCH0 + h0) || dragging(P_TOUCH0 + h1);
        const float v0 = value(h0), v1 = value(h1);

        save();
        globalAlpha(mapped ? 1.f : 0.45f);
        const bool lit = (c.type == "button" && (active || v0 >= 0.5f)) || (c.type == "toggle" && v0 >= 0.5f);
        beginPath(); roundedRect(b.x, b.y, b.w, b.h, r);
        fillColor(lit ? col : C_PANEL); fill();
        strokeColor(active ? Color(255, 255, 255) : lit ? col : C_LINE); strokeWidth(1); stroke();
        intersectScissor(b.x, b.y, b.w, b.h);

        std::string valText;
        if (c.type == "fader") {
            const bool vert = b.h >= b.w;
            beginPath();
            if (vert) roundedRect(b.x, b.y + b.h * (1 - v0), b.w, b.h * v0, r);
            else roundedRect(b.x, b.y, b.w * v0, b.h, r);
            fillColor(col.withAlpha(0.85f)); fill();
            beginPath();
            if (vert) rect(b.x, b.y + b.h * (1 - v0) - 1.5f * u, b.w, 3 * u);
            else rect(b.x + b.w * v0 - 1.5f * u, b.y, 3 * u, b.h);
            fillColor(Color(255, 255, 255, 0.9f)); fill();
            valText = textOf(h0);
        }
        else if (c.type == "knob") {
            const float s = std::min(b.w, b.h - 40 * u);
            const float rad = std::max(8.f, s * 0.34f);
            const float cx = b.x + b.w / 2, cy = b.y + b.h / 2;
            const float A0 = 0.75f * kPi, A1 = 2.25f * kPi, a = A0 + (A1 - A0) * v0;
            lineCap(ROUND);
            beginPath(); arc(cx, cy, rad, A0, A1, CW); strokeColor(Color(46, 53, 66)); strokeWidth(rad * 0.26f); stroke();
            if (v0 > 0.001f) { beginPath(); arc(cx, cy, rad, A0, a, CW); strokeColor(col); strokeWidth(rad * 0.26f); stroke(); }
            beginPath();
            moveTo(cx + (rad * 0.12f) * std::cos(a), cy + (rad * 0.12f) * std::sin(a));
            lineTo(cx + (rad * 0.6f) * std::cos(a), cy + (rad * 0.6f) * std::sin(a));
            strokeColor(Color(255, 255, 255)); strokeWidth(std::max(2.f, rad * 0.12f)); stroke();
            valText = textOf(h0);
        }
        else if (c.type == "toggle") {
            valText = textOf(h0);
        }
        else if (c.type == "xy") {
            const float px = b.x + b.w * v0, py = b.y + b.h * (1 - v1);
            beginPath(); rect(px - 1, b.y, 2, b.h); rect(b.x, py - 1, b.w, 2); fillColor(col.withAlpha(0.35f)); fill();
            beginPath(); circle(px, py, 14 * u); fillColor(col); fill();
            strokeColor(Color(255, 255, 255, 0.85f)); strokeWidth(3 * u); stroke();
            const std::string t0 = textOf(h0), t1 = textOf(h1);
            valText = t0.empty() ? t1 : t1.empty() ? t0 : t0 + "  \xc2\xb7  " + t1;
        }

        // Label, value text, and the slot number (= "Touch N" in Live)
        const bool centred = c.type == "button" || c.type == "toggle";
        const std::string lbl = !c.label.empty() ? c.label : c.names[0];
        fillColor(lit || c.type == "fader" ? Color(255, 255, 255) : C_TEXT);
        fontSize((centred ? 15 : 13) * u);
        if (centred) label(b.x + b.w / 2, b.y + b.h / 2, b.w - 16 * u, lbl, ALIGN_CENTER | ALIGN_MIDDLE);
        else label(b.x + 8 * u, b.y + 6 * u, b.w - 34 * u, lbl, ALIGN_LEFT | ALIGN_TOP);
        if (!valText.empty()) {
            fillColor(c.type == "fader" ? Color(255, 255, 255) : lit ? Color(255, 255, 255, 0.8f) : C_MUTED);
            fontSize(12 * u);
            if (centred) label(b.x + b.w / 2, b.y + b.h - 6 * u, b.w - 16 * u, valText, ALIGN_CENTER | ALIGN_BOTTOM);
            else label(b.x + 8 * u, b.y + b.h - 6 * u, b.w - 16 * u, valText, ALIGN_LEFT | ALIGN_BOTTOM);
        }
        fillColor(lit ? Color(255, 255, 255, 0.75f) : C_MUTED.withAlpha(0.8f));
        fontSize(11 * u);
        textAlign(ALIGN_RIGHT | ALIGN_TOP);
        const std::string num = std::to_string(c.slot + 1);
        text(b.x + b.w - 7 * u, b.y + 6 * u, num.c_str(), nullptr);
        restore();
    }

    // ---- Mouse -----------------------------------------------------------------------------
    struct Drag { int param; float value; Drag() : param(-1), value(0) {} };
    struct CtlBox { Box b; int index; CtlBox(const Box& b_, int i) : b(b_), index(i) {} };

    // Values go to the plugin directly (so Rack follows the mouse exactly) and to Live (so it can
    // record them); the plugin ignores Live's copy until shortly after release (settle).
    void beginEdit(int slot, int param, float v) {
        drag[slot].param = param;
        if (RackBridgeSend* p = plugin()) p->windowEdit(param - P_TOUCH0, true);
        editParameter(param, true);
        setValue(slot, v);
    }
    void setValue(int slot, float v) {
        if (drag[slot].param < 0) return;
        v = std::max(0.f, std::min(1.f, v));
        drag[slot].value = v;
        vals[drag[slot].param - P_TOUCH0] = v;
        if (RackBridgeSend* p = plugin()) p->windowValue(drag[slot].param - P_TOUCH0, v);
        setParameterValue(drag[slot].param, v);
        repaint();
    }
    void endEdits() {
        for (auto& d : drag) {
            if (d.param < 0) continue;
            editParameter(d.param, false);
            settle.push_back(std::make_pair(d.param - P_TOUCH0, d.value));
            d.param = -1;
        }
        if (!settle.empty()) settleAt = touchNow() + 0.15;
    }

    // A button is held at least this long, so press and release never share an audio block
    static constexpr double MIN_PRESS = 0.08;
    void finishButton() {
        setValue(0, 0.f);
        endEdits();
        activeCtl = -1;
        repaint();
    }

    void fromPointer(const TouchControl& c, const Box& b, double x, double y) {
        if (c.type == "fader") setValue(0, b.h >= b.w ? float(1 - (y - b.y) / b.h) : float((x - b.x) / b.w));
        else if (c.type == "xy") { setValue(0, float((x - b.x) / b.w)); setValue(1, float(1 - (y - b.y) / b.h)); }
        else if (c.type == "knob") {
            const float span = std::max(120.f * u, std::min(b.w, b.h) * 1.6f);
            setValue(0, startV + float((startY - y) + (x - startX)) / span);
        }
    }

    const CtlBox* controlAt(double x, double y) const {
        for (auto& cb : ctlBoxes) if (cb.b.contains(x, y)) return &cb;
        return nullptr;
    }

    void stepParam(uint32_t p, int now, int delta, int lo, int hi) {
        const int v = std::max(lo, std::min(hi, now + delta));
        if (v == now) return;
        editParameter(p, true);
        setParameterValue(p, (float)v);
        editParameter(p, false);
        if (p == P_STREAM) stream = v; else retDelay = v;
        repaint();
    }

    bool onMouse(const MouseEvent& ev) override {
        if (ev.button != 1) return false;
        const double x = ev.pos.getX(), y = ev.pos.getY();
        if (!ev.press) {
            if (activeCtl >= 0 && activeCtl < (int)layout.controls.size() && layout.controls[activeCtl].type == "button") {
                const double held = touchNow() - pressTime;
                if (held < MIN_PRESS) releaseAt = pressTime + MIN_PRESS;
                else finishButton();
                return true;
            }
            endEdits();
            activeCtl = -1;
            repaint();
            return true;
        }
        if (menuOpen) {
            const int i = menuItemAt(x, y);
            if (i >= 0) {
                const std::vector<MenuItem> items = menuItems();
                if (items[i].enabled && !items[i].key.empty()) setState("vessel", items[i].key.c_str());
            }
            menuOpen = false;
            repaint();
            return true;
        }
        if (vesselBox.contains(x, y)) { menuOpen = true; hoverItem = -1; repaint(); return true; }
        if (streamMinus.contains(x, y)) { stepParam(P_STREAM, stream, -1, 1, 16); return true; }
        if (streamPlus.contains(x, y))  { stepParam(P_STREAM, stream, +1, 1, 16); return true; }
        if (delayMinus.contains(x, y))  { stepParam(P_RET_DELAY, retDelay, -10, 10, 250); return true; }
        if (delayPlus.contains(x, y))   { stepParam(P_RET_DELAY, retDelay, +10, 10, 250); return true; }
        for (size_t i = 0; i < tabBoxes.size(); ++i) {
            if (tabBoxes[i].contains(x, y)) { page = (int)i; repaint(); return true; }
        }
        if (const CtlBox* cb = controlAt(x, y)) {
            const TouchControl& c = layout.controls[cb->index];
            activeCtl = cb->index;
            activeBox = cb->b;
            const int p0 = P_TOUCH0 + handleOf(c, 0);
            if (releaseAt > 0) { releaseAt = 0; finishButton(); }
            if (c.type == "button") { beginEdit(0, p0, 1.f); pressTime = touchNow(); }
            else if (c.type == "toggle") { beginEdit(0, p0, value(handleOf(c, 0)) >= 0.5f ? 0.f : 1.f); }
            else {
                startV = value(handleOf(c, 0)); startX = x; startY = y;
                beginEdit(0, p0, startV);
                if (c.type == "xy") beginEdit(1, P_TOUCH0 + handleOf(c, 1), value(handleOf(c, 1)));
                fromPointer(c, cb->b, x, y);
            }
            return true;
        }
        return false;
    }

    bool onMotion(const MotionEvent& ev) override {
        const double x = ev.pos.getX(), y = ev.pos.getY();
        if (menuOpen) {
            const int i = menuItemAt(x, y);
            if (i != hoverItem) { hoverItem = i; repaint(); }
            return true;
        }
        if (activeCtl >= 0 && activeCtl < (int)layout.controls.size() && drag[0].param >= 0) {
            const TouchControl& c = layout.controls[activeCtl];
            if (c.type != "button" && c.type != "toggle") fromPointer(c, activeBox, x, y);
            return true;
        }
        return false;
    }

    bool onScroll(const ScrollEvent& ev) override {
        if (activeCtl >= 0 || menuOpen) return false;
        const CtlBox* cb = controlAt(ev.pos.getX(), ev.pos.getY());
        if (!cb) return false;
        const TouchControl& c = layout.controls[cb->index];
        if (c.type != "fader" && c.type != "knob") return false;
        const int h = handleOf(c, 0);
        const float v = std::max(0.f, std::min(1.f, value(h) + 0.02f * (float)ev.delta.getY()));
        editParameter(P_TOUCH0 + h, true);
        setParameterValue(P_TOUCH0 + h, v);
        editParameter(P_TOUCH0 + h, false);
        vals[h] = v;
        repaint();
        return true;
    }

    float u = 1.f;
    double lastRefresh = 0;

    SendStatus status;
    std::vector<VesselInfo> vessels;
    TouchLayout layout;
    std::vector<std::string> texts;
    float vals[TOUCH_HANDLES] = {};
    bool known[TOUCH_HANDLES] = {};
    int page = 0;

    int stream = 1, retDelay = 50;
    int manual[4] = {0, 0, 0, 0};
    bool retActive = false;

    Box vesselBox, menuBox, streamMinus, streamPlus, delayMinus, delayPlus;
    std::vector<Box> tabBoxes;
    std::vector<CtlBox> ctlBoxes;
    bool menuOpen = false;
    int hoverItem = -1;

    Drag drag[2];
    std::vector<std::pair<int, float>> settle;
    double settleAt = 0, releaseAt = 0, pressTime = 0;
    int activeCtl = -1;
    Box activeBox;
    float startV = 0;
    double startX = 0, startY = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RackBridgeSendUI)
};

UI* createUI() { return new RackBridgeSendUI(); }

END_NAMESPACE_DISTRHO

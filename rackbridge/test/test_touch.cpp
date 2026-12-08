// Tests the plugin's touch link (common/RackBridgeTouch.hpp) against the real TouchServer.
// Linux:  g++ -std=c++17 -O1 -pthread -I. test/test_touch.cpp vcv-receiver/src/TouchServer.cpp -o /tmp/test_touch
#include "../common/RackBridgeTouch.hpp"
#include "../vcv-receiver/src/TouchServer.hpp"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace rackbridge;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++failures; } else std::printf("ok   %s\n", #c); } while (0)

static void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

template <typename F> static bool waitFor(F f, int ms) {
    for (int t = 0; t < ms; t += 10) { if (f()) return true; sleepMs(10); }
    return f();
}

// A fake Touch Panel: real TouchServer, values pushed every 30 ms like the module does.
struct FakePanel {
    touch::TouchServer server;
    std::mutex m;
    float vals[TOUCH_HANDLES] = {};
    bool mapped[TOUCH_HANDLES] = {};
    std::vector<std::pair<int, float>> sets;
    std::atomic<bool> run{true};
    std::thread pusher;

    void start(uint16_t port) {
        server.onSet = [this](int h, float v) {
            std::lock_guard<std::mutex> lk(m);
            sets.push_back({h, v});
            if (h >= 0 && h < TOUCH_HANDLES) vals[h] = v;
        };
        mapped[0] = mapped[2] = mapped[10] = mapped[11] = true;
        vals[0] = 0.25f; vals[2] = 0.f; vals[10] = 0.5f; vals[11] = 0.75f;
        server.start(port, "<html></html>");
        server.setLayout(R"({"t":"layout","cols":8,"rows":4,"pages":["Main","FX → out"],"controls":[
          {"i":0,"type":"fader","page":0,"x":0,"y":0,"w":1,"h":4,"label":"Cutoff","color":"#e8743b","maps":[{"h":0,"name":"VCF › Freq"}]},
          {"i":1,"type":"button","page":0,"x":1,"y":0,"w":2,"h":2,"label":"Trig","color":"#ed4a7b","maps":[{"h":2,"name":"Seq › Run"}]},
          {"i":3,"type":"knob","page":1,"x":0,"y":0,"w":2,"h":2,"label":"Free","color":"#bf399e","maps":[{"h":-1,"name":""}]},
          {"i":5,"type":"xy","page":0,"x":3,"y":0,"w":4,"h":3,"label":"Morph","color":"#525df4","maps":[{"h":10,"name":"Osc › Wave"},{"h":11,"name":"Osc › Fold"}]}
        ]})");
        pusher = std::thread([this] {
            while (run) {
                std::string v = R"({"t":"values","v":[)";
                {
                    std::lock_guard<std::mutex> lk(m);
                    bool first = true;
                    char b[64];
                    for (int h = 0; h < TOUCH_HANDLES; ++h) {
                        if (!mapped[h]) continue;
                        std::snprintf(b, sizeof b, "%s[%d,%.4f,\"%.0f%%\"]", first ? "" : ",", h, vals[h], vals[h] * 100);
                        v += b;
                        first = false;
                    }
                }
                v += "]}";
                server.setValues(v);
                sleepMs(30);
            }
        });
    }
    void stop() {
        run = false;
        if (pusher.joinable()) pusher.join();
        server.stop();
    }
    int setsFor(int h) { std::lock_guard<std::mutex> lk(m); int n = 0; for (auto& s : sets) if (s.first == h) ++n; return n; }
    float lastSet(int h) { std::lock_guard<std::mutex> lk(m); float v = -1; for (auto& s : sets) if (s.first == h) v = s.second; return v; }
    void setVal(int h, float v) { std::lock_guard<std::mutex> lk(m); vals[h] = v; }
    void unmap(int h) { std::lock_guard<std::mutex> lk(m); mapped[h] = false; }
};

static void testJson() {
    Json j;
    CHECK(Json::parse(R"({"a":[1,-2.5e1,"x\"yé🎹"],"b":{"c":true,"d":null},"e":""})", j));
    CHECK(j.get("a") && j.get("a")->arr.size() == 3);
    CHECK(j.get("a")->arr[1].num == -25.0);
    CHECK(j.get("a")->arr[2].str == "x\"y\xc3\xa9\xf0\x9f\x8e\xb9");
    CHECK(j.get("b") && j.get("b")->get("c") && j.get("b")->get("c")->b);
    CHECK(!Json::parse("{\"a\":1", j));
    CHECK(!Json::parse("[1,2] x", j));
}

static void testVesselList() {
    VesselList l;
    std::string chosen;
    uint32_t chosenIp = 0;
    VesselInfo v;
    CHECK(!l.pick(chosen, chosenIp, v));                    // nobody there
    l.seen("pi4", 0xC0A856C1, 9080);
    CHECK(l.pick(chosen, chosenIp, v) && chosen == "pi4" && chosenIp == 0xC0A856C1 && v.touchPort == 9080); // only one: used and remembered
    l.seen("studio", 0xC0A85602, 0);
    CHECK(l.pick(chosen, chosenIp, v) && v.name == "pi4");  // the choice sticks with two around
    std::string none; uint32_t noneIp = 0;
    CHECK(!l.pick(none, noneIp, v));                        // two and no choice: wait
    std::string gone = "rig2"; uint32_t goneIp = 0;
    CHECK(!l.pick(gone, goneIp, v));                        // chosen one missing: no fallback
    // Two Vessels with the same hostname: the saved address decides, and it doesn't flip
    l.seen("vessel", 0xC0A85610, 9080);
    l.seen("vessel", 0xC0A85611, 9080);
    std::string dup = "vessel"; uint32_t dupIp = 0xC0A85610;
    CHECK(l.pick(dup, dupIp, v) && v.ip == 0xC0A85610);
    l.seen("vessel", 0xC0A85611, 9080);                     // the other one answers again
    CHECK(l.pick(dup, dupIp, v) && v.ip == 0xC0A85610);
    // The chosen one got a new address from DHCP: followed, and the new address remembered
    CHECK(l.current().size() == 4);
    VesselList later;                                       // (the old address has gone stale)
    later.seen("pi4", 0xC0A856C8, 9081);
    CHECK(later.pick(chosen, chosenIp, v) && v.ip == 0xC0A856C8 && v.touchPort == 9081 && chosenIp == 0xC0A856C8);
}

static void testLink() {
    const uint16_t PORT = 19080;
    const uint32_t LOCAL = 0x7F000001;
    FakePanel panel;
    panel.start(PORT);

    TouchLink link;
    link.setTarget(LOCAL, PORT);
    CHECK(waitFor([&] { return link.isConnected(); }, 3000));
    CHECK(waitFor([&] { return link.isKnown(0) && link.isKnown(11); }, 2000));

    TouchLayout l;
    std::vector<std::string> texts;
    CHECK(waitFor([&] { link.snapshot(l, texts); return l.controls.size() == 4; }, 2000));
    CHECK(l.pages.size() == 2 && l.pages[1] == "FX \xe2\x86\x92 out");
    CHECK(l.controls[3].type == "xy" && l.controls[3].numHandles == 2 && l.controls[3].handles[1] == 11);
    CHECK(l.controls[2].handles[0] == -1);                  // unmapped knob
    CHECK(l.controls[0].color == 0xe8743b);
    CHECK(texts[0] == "25%");

    // First values from Rack are flagged for the host
    float v = -1;
    CHECK(link.takeRemoteChange(0, v) && std::fabs(v - 0.25f) < 1e-4f);
    CHECK(!link.takeRemoteChange(0, v));                     // flag clears
    CHECK(link.takeRemoteChange(11, v) && std::fabs(v - 0.75f) < 1e-4f);
    CHECK(!link.isKnown(6));                                 // not mapped

    // Plugin -> Rack
    link.set(0, 0.9f);
    CHECK(waitFor([&] { return panel.setsFor(0) == 1; }, 1000));
    CHECK(std::fabs(panel.lastSet(0) - 0.9f) < 1e-4f);
    sleepMs(600);
    CHECK(!link.takeRemoteChange(0, v));                     // Rack's echo isn't sent back to the host
    CHECK(std::fabs(link.value(0) - 0.9f) < 1e-4f);

    // Same value again: nothing sent
    link.set(0, 0.9f);
    sleepMs(200);
    CHECK(panel.setsFor(0) == 1);

    // A value that's back to what Rack has before it was sent: the older one is dropped, not sent
    // (Live can hand the plugin a stale value and then the right one within one audio block)
    link.set(0, 0.3f);
    link.set(0, 0.9f);
    sleepMs(200);
    CHECK(panel.setsFor(0) == 1);
    CHECK(std::fabs(panel.lastSet(0) - 0.9f) < 1e-4f);

    // Unknown handle: ignored (a new plugin mustn't reset the patch)
    link.set(6, 0.3f);
    sleepMs(200);
    CHECK(panel.setsFor(6) == 0);

    // A burst of automation is rate-limited but the last value always arrives
    for (int k = 1; k <= 100; ++k) { link.set(10, k / 100.f); sleepMs(1); }
    CHECK(waitFor([&] { return std::fabs(panel.lastSet(10) - 1.0f) < 1e-4f; }, 1000));
    const int n10 = panel.setsFor(10);
    std::printf("     100 changes in ~100 ms sent as %d messages\n", n10);
    CHECK(n10 >= 2 && n10 <= 20);

    // Rack -> plugin (someone touched the Pi's screen)
    link.takeRemoteChange(2, v);                             // its first value, already flagged
    panel.setVal(2, 1.f);
    CHECK(waitFor([&] { return link.takeRemoteChange(2, v); }, 1000));
    CHECK(std::fabs(v - 1.f) < 1e-4f);

    // A control is unmapped in Rack
    panel.unmap(11);
    CHECK(waitFor([&] { return !link.isKnown(11); }, 1000));
    link.set(11, 0.1f);
    sleepMs(200);
    CHECK(panel.setsFor(11) == 0);

    // Rack restarts: the link reconnects and learns everything again
    panel.stop();
    CHECK(waitFor([&] { return !link.isConnected(); }, 2000));
    CHECK(!link.isKnown(0));
    {
        FakePanel panel2;
        panel2.start(PORT);
        CHECK(waitFor([&] { return link.isConnected() && link.isKnown(0); }, 5000));
        CHECK(link.takeRemoteChange(0, v) && std::fabs(v - 0.25f) < 1e-4f);

        // Switching Vessel (port 0 = none) disconnects
        link.setTarget(0, 0);
        CHECK(waitFor([&] { return !link.isConnected(); }, 1000));
        CHECK(!link.isKnown(0));
        panel2.stop();
    }

    // Nobody listening: no hang, no connection
    link.setTarget(LOCAL, PORT + 1);
    sleepMs(300);
    CHECK(!link.isConnected());
}

int main() {
    testJson();
    testVesselList();
    testLink();
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}

// RackBridge Send — VST3 instrument for Ableton Live.
// Streams the track's MIDI plus host tempo/transport to a RackBridge Receiver module in VCV Rack over UDP,
// plays the audio the Receiver sends back from its RET inputs on this track, and mirrors the patch's
// Touch Panel as 96 automatable parameters ("Touch 1" ... "Touch 48 Y").
//
// The class lives in a header so the plugin window (RackBridgeSendUI.cpp) can read its state
// directly (DISTRHO_PLUGIN_WANT_DIRECT_ACCESS).
#pragma once

#include "DistrhoPlugin.hpp"
#include "../common/RackBridgeProtocol.hpp"
#include "../common/RackBridgeSocket.hpp"
#include "../common/RackBridgeAudio.hpp"
#include "../common/RackBridgeTouch.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

START_NAMESPACE_DISTRHO

using namespace rackbridge;

enum Params {
    P_STREAM = 0,
    P_IP1, P_IP2, P_IP3, P_IP4,
    P_LINKED,
    P_RET_DELAY,
    P_RET_ACTIVE,
    P_TOUCH0,                            // handle h is parameter P_TOUCH0 + h
    P_COUNT = P_TOUCH0 + TOUCH_HANDLES
};

static inline double nowSeconds() { return touchNow(); }

static inline std::string ipString(uint32_t ip) {
    char b[20];
    std::snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return b;
}

// What the window shows in its top bar
struct SendStatus {
    std::string chosen;      // saved hostname, "" = none
    uint32_t chosenIp = 0;
    bool manual = false;     // a Manual IP is set
    bool found = false;      // the chosen (or manual) Vessel is answering
    std::string name;        // the one in use
    uint32_t ip = 0;
    uint16_t touchPort = 0;  // 0 = no Touch Panel in its patch
    bool touchPortGuessed = false; // a Receiver before 2.2: touchPort is the default, not known
    bool searching = false;  // still waiting for answers before picking one by itself
    bool linked = false;
    bool touchConnected = false;
    bool touchFailed = false;    // nothing answered on the touch port
};

class RackBridgeSend : public Plugin {
public:
    RackBridgeSend() : Plugin(P_COUNT, 0, 1) {
        for (int h = 0; h < TOUCH_HANDLES; ++h) { touchVal[h] = 0.f; windowEditing[h] = false; }
        sock.open();
        running = true;
        netThread = std::thread([this] { networkLoop(); });
    }

    ~RackBridgeSend() override {
        running = false;
        if (netThread.joinable()) netThread.join();
        sock.close();
    }

    // ---- For the window -------------------------------------------------------------------
    SendStatus status() {
        std::lock_guard<std::mutex> lk(statusMtx);
        SendStatus s = st;
        s.linked = isLinked();
        s.touchConnected = link.isConnected();
        s.touchFailed = link.connectFailed();
        return s;
    }
    std::vector<VesselInfo> vesselList() { return vessels.current(); }
    TouchLink& touch() { return link; }
    float touchValue(int h) const { return touchVal[h].load(); }

    // While the window is moving a control, its values come straight from the window, and the
    // values Live passes in for it are ignored. Live hands every window edit to the plugin a second
    // time in a later audio block, and when several land in one block DPF applies the oldest, so
    // those copies would make the control jump back. (Automation is ignored too while you hold a
    // control, as Live does for its own knobs.)
    void windowEdit(int h, bool on) {
        if (h >= 0 && h < TOUCH_HANDLES) windowEditing[h] = on;
    }
    void windowValue(int h, float v) {
        if (h < 0 || h >= TOUCH_HANDLES) return;
        v = std::max(0.f, std::min(1.f, v));
        touchVal[h] = v;
        link.set(h, v);
    }

    // The state value for a Vessel: "hostname a.b.c.d"
    static std::string vesselKey(const std::string& name, uint32_t ip) { return name + " " + ipString(ip); }

protected:
    const char* getLabel() const override { return "RackBridgeSend"; }
    const char* getDescription() const override {
        return "Sends MIDI and sample-accurate tempo/transport to a RackBridge Receiver module in VCV Rack over the network, "
               "plays the audio it sends back, and mirrors the patch's Touch Panel as automatable parameters.";
    }
    const char* getMaker() const override { return "RackBridge"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(1, 2, 0); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override {
        port.groupId = kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
    }

    void initParameter(uint32_t index, Parameter& p) override {
        p.hints = kParameterIsAutomatable | kParameterIsInteger;
        if (index >= P_TOUCH0) {
            const int h = (int)index - P_TOUCH0;
            const int slot = h / 2 + 1;
            char name[32], sym[32];
            if (h & 1) { std::snprintf(name, sizeof name, "Touch %d Y", slot); std::snprintf(sym, sizeof sym, "touch%dy", slot); }
            else       { std::snprintf(name, sizeof name, "Touch %d", slot);   std::snprintf(sym, sizeof sym, "touch%d", slot); }
            p.name = name; p.symbol = sym;
            p.hints = kParameterIsAutomatable;
            p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0;
            return;
        }
        switch (index) {
        case P_STREAM:
            p.name = "Stream"; p.symbol = "stream";
            p.ranges.min = 1; p.ranges.max = 16; p.ranges.def = 1;
            break;
        case P_IP1: case P_IP2: case P_IP3: case P_IP4: {
            static const char* names[] = {"Manual IP 1", "Manual IP 2", "Manual IP 3", "Manual IP 4"};
            static const char* syms[]  = {"ip1", "ip2", "ip3", "ip4"};
            p.name = names[index - P_IP1]; p.symbol = syms[index - P_IP1];
            p.ranges.min = 0; p.ranges.max = 255; p.ranges.def = 0;
            break;
        }
        case P_LINKED:
            p.name = "Linked"; p.symbol = "linked";
            p.hints = kParameterIsOutput | kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0;
            break;
        case P_RET_DELAY:
            p.name = "Return delay"; p.symbol = "return_delay"; p.unit = "ms";
            p.ranges.min = 10; p.ranges.max = 250; p.ranges.def = 50;
            break;
        case P_RET_ACTIVE:
            p.name = "Return playing"; p.symbol = "return_playing";
            p.hints = kParameterIsOutput | kParameterIsBoolean | kParameterIsInteger;
            p.ranges.min = 0; p.ranges.max = 1; p.ranges.def = 0;
            break;
        }
    }

    void initState(uint32_t, State& s) override {
        s.key = "vessel";
        s.label = "Vessel";
        s.defaultValue = "";
        s.hints = kStateIsHostReadable;
    }

    String getState(const char* key) const override {
        if (std::strcmp(key, "vessel") != 0) return String();
        std::lock_guard<std::mutex> lk(choiceMtx);
        return String(chosen.empty() ? "" : vesselKey(chosen, chosenIp).c_str());
    }

    void setState(const char* key, const char* value) override {
        if (std::strcmp(key, "vessel") != 0) return;
        std::string v = value ? value : "";
        std::string name = v;
        uint32_t ip = 0;
        const size_t sp = v.find(' ');
        if (sp != std::string::npos) {
            name = v.substr(0, sp);
            unsigned a, b, c, d;
            if (std::sscanf(v.c_str() + sp + 1, "%u.%u.%u.%u", &a, &b, &c, &d) == 4)
                ip = (a << 24) | (b << 16) | (c << 8) | d;
        }
        {
            std::lock_guard<std::mutex> lk(choiceMtx);
            chosen = name;
            chosenIp = ip;
        }
        target = 0;  // re-resolve now
        resolveNow = true;
    }

    float getParameterValue(uint32_t index) const override {
        if (index >= P_TOUCH0 && index < P_COUNT) return touchVal[index - P_TOUCH0].load();
        switch (index) {
        case P_STREAM: return stream.load();
        case P_IP1: case P_IP2: case P_IP3: case P_IP4: return ip[index - P_IP1].load();
        case P_LINKED: return isLinked() ? 1.f : 0.f;
        case P_RET_DELAY: return (float)retDelayMs.load();
        case P_RET_ACTIVE: return retPlaying.load() ? 1.f : 0.f;
        }
        return 0.f;
    }

    void setParameterValue(uint32_t index, float value) override {
        if (index >= P_TOUCH0 && index < P_COUNT) {
            // From Live (automation, its knob, or the plugin window): on to the Touch Panel
            const int h = (int)index - P_TOUCH0;
            if (windowEditing[h].load()) return;  // the window is moving it (see windowEdit)
            const float v = std::max(0.f, std::min(1.f, value));
            touchVal[h] = v;
            link.set(h, v);
            return;
        }
        const int v = (int)std::lround(value);
        switch (index) {
        case P_STREAM:
            if (v != stream.load()) { stream = std::max(1, std::min(16, v)); target = 0; resolveNow = true; }
            break;
        case P_IP1: case P_IP2: case P_IP3: case P_IP4:
            if (v != ip[index - P_IP1].load()) { ip[index - P_IP1] = std::max(0, std::min(255, v)); target = 0; resolveNow = true; }
            break;
        case P_RET_DELAY:
            retDelayMs = std::max(10, std::min(250, v));
            break;
        }
    }

    void activate() override {
        hostFrame = 0;
        seq = 0;
        session = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count() ^ (uint32_t)(uintptr_t)this;
        if (session == 0) session = 1;
    }

    void deactivate() override {
        // Release any hanging notes on the receiver: All Notes Off on every channel.
        WireEvent evs[16];
        for (int c = 0; c < 16; ++c) {
            evs[c].offset = 0; evs[c].size = 3;
            evs[c].data[0] = uint8_t(0xB0 | c); evs[c].data[1] = 123; evs[c].data[2] = 0;
        }
        sendBlock(0, 0, evs, 16);
    }

    void run(const float**, float** outputs, uint32_t frames,
             const MidiEvent* midiEvents, uint32_t midiEventCount) override {
        // Touch values Rack changed (the Pi's screen, or a knob turned in Rack): tell Live
        for (int h = 0; h < TOUCH_HANDLES; ++h) {
            float v;
            if (link.takeRemoteChange(h, v)) {
                touchVal[h] = v;
                requestParameterValueChange(P_TOUCH0 + h, v);
            }
        }

        // Audio sent back from Rack (silence if none)
        while (auto* s = audioQueue.peek()) {
            player.onPacket(s->data, s->len);
            audioQueue.pop();
        }
        player.targetSec = retDelayMs.load() / 1000.0;
        player.render(outputs[0], outputs[1], (int)frames, getSampleRate());
        retPlaying = player.playing;

        // Copy short MIDI messages (SysEx is skipped).
        WireEvent evs[MAX_EVENTS_PER_PACKET * 4];
        uint32_t n = 0;
        for (uint32_t i = 0; i < midiEventCount && n < MAX_EVENTS_PER_PACKET * 4; ++i) {
            const MidiEvent& e = midiEvents[i];
            if (e.size == 0 || e.size > 3) continue;
            const uint8_t* d = e.size > MidiEvent::kDataSize ? e.dataExt : e.data;
            if (d[0] < 0x80 || d[0] >= 0xF0) continue;
            WireEvent& w = evs[n++];
            w.offset = (uint16_t)std::min<uint32_t>(e.frame, 0xFFFF);
            w.size = (uint8_t)e.size;
            w.data[0] = d[0]; w.data[1] = e.size > 1 ? d[1] : 0; w.data[2] = e.size > 2 ? d[2] : 0;
        }

        sendBlock(frames, getSampleRate(), evs, n);
        hostFrame += frames;
    }

private:
    void sendBlock(uint32_t frames, double sampleRate, const WireEvent* evs, uint32_t n) {
        const Endpoint to = Endpoint::unpack(target.load());
        if (!to.valid()) return;

        const TimePosition& tp = getTimePosition();
        uint8_t flags = 0;
        if (tp.playing) flags |= FLAG_PLAYING;

        double ppq = 0.0;
        float bpb = 4.f, btype = 4.f;
        if (tp.bbt.valid) {
            flags |= FLAG_POSITION_VALID;
            bpb = tp.bbt.beatsPerBar; btype = tp.bbt.beatType;
            // Invert DPF's VST3 quarter-note -> bar/beat/tick conversion.
            const int ppqPerBar = (int)(bpb * 4 / btype);
            const double beatInBar = (tp.bbt.beat - 1) + tp.bbt.tick / tp.bbt.ticksPerBeat;
            ppq = (tp.bbt.bar - 1) * (double)ppqPerBar + beatInBar * ppqPerBar / bpb;
        }

        uint8_t buf[MAX_PACKET_BYTES];
        uint32_t sent = 0;
        do {
            const uint32_t chunk = std::min<uint32_t>(n - sent, MAX_EVENTS_PER_PACKET);
            DataPacket pk{};
            initHeader(pk.hdr, PKT_DATA, (uint8_t)stream.load(), session, seq++,
                       flags | (sent > 0 ? FLAG_CONTINUATION : 0));
            pk.hostFrame = hostFrame;
            pk.sampleRate = (uint32_t)std::lround(sampleRate > 0 ? sampleRate : getSampleRate());
            pk.blockFrames = frames;
            pk.tempo = tp.bbt.beatsPerMinute > 0 ? tp.bbt.beatsPerMinute : 120.0;
            pk.ppq = ppq;
            pk.beatsPerBar = bpb;
            pk.beatType = btype;
            pk.numEvents = (uint16_t)chunk;
            std::memcpy(buf, &pk, sizeof pk);
            std::memcpy(buf + sizeof pk, evs + sent, chunk * sizeof(WireEvent));
            sock.sendTo(buf, sizeof pk + chunk * sizeof(WireEvent), to);
            sent += chunk;
        } while (sent < n);
    }

    uint32_t manualIp() const {
        return (uint32_t(ip[0].load()) << 24) | (uint32_t(ip[1].load()) << 16) | (uint32_t(ip[2].load()) << 8) | uint32_t(ip[3].load());
    }

    bool isLinked() const { return target.load() != 0 && nowSeconds() - lastHello.load() < 5.0; }

    // Picks the Vessel to talk to from the ones that answered, and points MIDI and touch at it.
    void resolve(uint16_t port) {
        SendStatus s;
        VesselInfo v;
        const uint32_t m = manualIp();
        {
            std::lock_guard<std::mutex> lk(choiceMtx);
            s.chosen = chosen;
            s.chosenIp = chosenIp;
        }
        if (m) {
            // A Manual IP wins over the list
            s.manual = true;
            for (auto& e : vessels.current()) if (e.ip == m) { v = e; s.found = true; }
        }
        else {
            std::string c = s.chosen;
            uint32_t cip = s.chosenIp;
            // With nothing chosen, give every Vessel time to answer before taking the only one
            s.searching = c.empty() && nowSeconds() - searchStart < 2.0;
            s.found = !s.searching && vessels.pick(c, cip, v);
            if (s.found && (c != s.chosen || cip != s.chosenIp)) {
                // First Vessel seen, or the chosen one has a new address: remember it
                std::lock_guard<std::mutex> lk(choiceMtx);
                if (chosen == s.chosen) { chosen = c; chosenIp = cip; }
                s.chosen = c;
                s.chosenIp = cip;
            }
        }
        if (s.found) {
            Endpoint t; t.ip = v.ip; t.port = port;
            target = t.pack();
            lastHello = v.lastSeen;
            link.setTarget(v.ip, v.touchPort);
            s.name = v.name; s.ip = v.ip; s.touchPort = v.touchPort; s.touchPortGuessed = !v.saysTouchPort;
        }
        else {
            target = 0;
            link.setTarget(0, 0);
        }
        std::lock_guard<std::mutex> lk(statusMtx);
        st = s;
    }

    // Background thread: asks who's there (broadcast or manual IP), keeps the list of Vessels and the link fresh.
    void networkLoop() {
        sock.setRecvTimeoutMs(100);
        double lastQuery = 0, lastResolve = 0;
        uint8_t buf[MAX_PACKET_BYTES + 64];
        uint8_t lastStream = 0;
        while (running) {
            const double now = nowSeconds();
            const uint8_t sn = (uint8_t)stream.load();
            const uint16_t port = uint16_t(BASE_PORT + sn - 1);
            if (sn != lastStream) { lastStream = sn; vessels.clear(); searchStart = now; }  // a new stream has its own Receivers

            if (now - lastQuery > (isLinked() ? 2.0 : 0.5)) {
                lastQuery = now;
                PacketHeader q;
                initHeader(q, PKT_QUERY, sn, session, 0);
                Endpoint dst;
                dst.port = port;
                const uint32_t m = manualIp();
                dst.ip = m ? m : 0xFFFFFFFFu; // manual IP, or LAN broadcast
                sock.sendTo(&q, sizeof q, dst);
            }

            Endpoint from;
            const int len = sock.recvFrom(buf, sizeof buf, from);
            if (len > 0 && validHeader(buf, (size_t)len, sn)) {
                PacketHeader h;
                std::memcpy(&h, buf, sizeof h);
                if (h.type == PKT_HELLO) {
                    HelloPacket hp{};
                    std::memcpy(&hp, buf, std::min<size_t>((size_t)len, sizeof hp));
                    std::string name(hp.name, strnlen(hp.name, sizeof hp.name));
                    if (name.empty()) name = ipString(from.ip);
                    // Receivers before 2.2 don't say where their Touch Panel is: try the default port
                    const uint16_t tp = (size_t)len >= sizeof(HelloPacket) ? hp.touchPort : TOUCH_DEFAULT_PORT;
                    vessels.seen(name, from.ip, tp, (size_t)len >= sizeof(HelloPacket));
                    resolveNow = true;
                }
                else if (h.type == PKT_AUDIO) {
                    // Only the Vessel this track is linked to plays here
                    if (from.ip == Endpoint::unpack(target.load()).ip) audioQueue.push(buf, len);
                }
            }

            if (resolveNow.exchange(false) || nowSeconds() - lastResolve > 0.25) {
                lastResolve = nowSeconds();
                resolve(port);
            }
        }
    }

    UdpSocket sock;
    std::thread netThread;
    std::atomic<bool> running{false};
    std::atomic<int> stream{1};
    std::atomic<int> ip[4] = {{0}, {0}, {0}, {0}};
    std::atomic<uint64_t> target{0};
    std::atomic<double> lastHello{-100.0};
    std::atomic<int> retDelayMs{50};
    std::atomic<bool> retPlaying{false};
    std::atomic<bool> resolveNow{false};
    double searchStart = 0;        // network thread only
    PacketQueue<512> audioQueue;   // network thread -> audio thread
    ReturnPlayer player;           // audio thread only

    VesselList vessels;
    mutable std::mutex choiceMtx;
    std::string chosen;            // saved: the Vessel's hostname and last address
    uint32_t chosenIp = 0;
    std::mutex statusMtx;
    SendStatus st;

    TouchLink link;
    std::atomic<float> touchVal[TOUCH_HANDLES];
    std::atomic<bool> windowEditing[TOUCH_HANDLES];

    uint64_t hostFrame = 0;
    uint32_t seq = 0;
    uint32_t session = 1;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RackBridgeSend)
};

END_NAMESPACE_DISTRHO

// RackBridge Send — VST3 instrument for Ableton Live.
// Streams the track's MIDI plus host tempo/transport to a RackBridge Receiver module in VCV Rack over UDP,
// and plays the audio the Receiver sends back from its RET inputs on this track.

#include "DistrhoPlugin.hpp"
#include "../common/RackBridgeProtocol.hpp"
#include "../common/RackBridgeSocket.hpp"
#include "../common/RackBridgeAudio.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

START_NAMESPACE_DISTRHO

using namespace rackbridge;

enum Params {
    P_STREAM = 0,
    P_IP1, P_IP2, P_IP3, P_IP4,
    P_LINKED,
    P_RET_DELAY,
    P_RET_ACTIVE,
    P_COUNT
};

static double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

class RackBridgeSend : public Plugin {
public:
    RackBridgeSend() : Plugin(P_COUNT, 0, 0) {
        sock.open();
        running = true;
        netThread = std::thread([this] { networkLoop(); });
    }

    ~RackBridgeSend() override {
        running = false;
        if (netThread.joinable()) netThread.join();
        sock.close();
    }

protected:
    const char* getLabel() const override { return "RackBridgeSend"; }
    const char* getDescription() const override {
        return "Sends MIDI and sample-accurate tempo/transport to a RackBridge Receiver module in VCV Rack over the network, and plays the audio it sends back.";
    }
    const char* getMaker() const override { return "RackBridge"; }
    const char* getLicense() const override { return "ISC"; }
    uint32_t getVersion() const override { return d_version(1, 1, 0); }

    void initAudioPort(bool input, uint32_t index, AudioPort& port) override {
        port.groupId = kPortGroupStereo;
        Plugin::initAudioPort(input, index, port);
    }

    void initParameter(uint32_t index, Parameter& p) override {
        p.hints = kParameterIsAutomatable | kParameterIsInteger;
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

    float getParameterValue(uint32_t index) const override {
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
        const int v = (int)std::lround(value);
        switch (index) {
        case P_STREAM:
            if (v != stream.load()) { stream = std::max(1, std::min(16, v)); target = 0; }
            break;
        case P_IP1: case P_IP2: case P_IP3: case P_IP4:
            if (v != ip[index - P_IP1].load()) { ip[index - P_IP1] = std::max(0, std::min(255, v)); target = 0; }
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

    bool isLinked() const { return nowSeconds() - lastHello.load() < 5.0; }

    // Background thread: finds the receiver (broadcast or manual IP) and keeps the link fresh.
    void networkLoop() {
        sock.setRecvTimeoutMs(100);
        double lastQuery = 0;
        uint8_t buf[MAX_PACKET_BYTES + 64];
        while (running) {
            const double now = nowSeconds();
            const uint8_t st = (uint8_t)stream.load();
            const uint16_t port = uint16_t(BASE_PORT + st - 1);

            if (now - lastQuery > (isLinked() ? 2.0 : 0.5)) {
                lastQuery = now;
                PacketHeader q;
                initHeader(q, PKT_QUERY, st, session, 0);
                Endpoint dst;
                dst.port = port;
                const uint32_t m = manualIp();
                dst.ip = m ? m : 0xFFFFFFFFu; // manual IP, or LAN broadcast
                sock.sendTo(&q, sizeof q, dst);
                if (!isLinked()) target = 0;
            }

            Endpoint from;
            const int len = sock.recvFrom(buf, sizeof buf, from);
            if (len > 0 && validHeader(buf, (size_t)len, st)) {
                PacketHeader h;
                std::memcpy(&h, buf, sizeof h);
                if (h.type == PKT_HELLO) {
                    Endpoint t; t.ip = from.ip; t.port = port;
                    target = t.pack();
                    lastHello = nowSeconds();
                }
                else if (h.type == PKT_AUDIO) {
                    audioQueue.push(buf, len);
                }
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
    PacketQueue<512> audioQueue;   // network thread -> audio thread
    ReturnPlayer player;           // audio thread only

    uint64_t hostFrame = 0;
    uint32_t seq = 0;
    uint32_t session = 1;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RackBridgeSend)
};

Plugin* createPlugin() { return new RackBridgeSend(); }

END_NAMESPACE_DISTRHO

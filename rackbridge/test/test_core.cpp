// Offline simulation: sender (Ableton) -> jittery network -> receiver (Rack, block-quantised packet pickup).
#include "../vcv-receiver/src/RackBridgeCore.hpp"
#include <cstdio>
#include <random>
#include <vector>
using namespace rackbridge;

struct Pending { double arrive; std::vector<uint8_t> bytes; };

int main(int argc, char** argv) {
    const double hostSR = 44100, localSR = 48000;
    const int hostBlock = 256, rackBlock = 128;
    const double netBase = 0.002, netJitter = (argc > 1 ? atof(argv[1]) : 0.004); // seconds
    const double delayMs = (argc > 2 ? atof(argv[2]) : 0.0);
    const double bpm = 128.0, drift = 1.00003; // receiver clock runs 30 ppm fast
    std::mt19937 rng(1);
    std::exponential_distribution<double> jit(1.0 / (netJitter / 3 + 1e-9));

    Core core; core.setSampleRate(localSR); core.ppqn = 24; core.delaySec = delayMs / 1000; core.polyChannels = 4;

    std::vector<Pending> net;
    uint64_t hostFrame = 0; uint32_t seq = 0;
    const double playStart = 1.0;           // host starts transport at 1 s
    std::vector<double> noteSent, noteRecv, clockTimes, resetTimes;
    double lastGate = 0, lastClk = 0, lastRst = 0;

    const double simLen = 12.0;
    int64_t localFrame = 0;
    double nextHostBlockTime = 0;
    size_t netIdx = 0;
    while (localFrame / localSR < simLen) {
        const double tLocal = localFrame / localSR;           // receiver's notion of time
        const double tTrue = tLocal / drift;                  // "true" time
        // sender produces blocks in true time
        while (nextHostBlockTime <= tTrue) {
            const double hostT = hostFrame / hostSR;
            const bool playing = hostT >= playStart;
            const double ppq = playing ? (hostT - playStart) * bpm / 60.0 : 0.0;
            std::vector<WireEvent> evs;
            // a note every 16th note, on beat grid, sample accurate
            if (playing) {
                for (uint32_t f = 0; f < hostBlock; ++f) {
                    double q0 = ((hostFrame + f) / hostSR - playStart) * bpm / 60.0;
                    double q1 = ((hostFrame + f + 1) / hostSR - playStart) * bpm / 60.0;
                    if (std::floor(q1 * 4) > std::floor(q0 * 4) || (hostFrame + f) / hostSR == playStart) {
                        WireEvent w{ (uint16_t)f, 3, {0x90, 60, 100} }; evs.push_back(w);
                        WireEvent o{ (uint16_t)f, 3, {0x80, 60, 0} };
                        noteSent.push_back(std::ceil(q0 * 4) / 4 * 60.0 / bpm + playStart);
                        (void)o;
                    }
                }
            }
            DataPacket pk{};
            initHeader(pk.hdr, PKT_DATA, 1, 1234, seq++, (playing ? FLAG_PLAYING : 0) | FLAG_POSITION_VALID);
            pk.hostFrame = hostFrame; pk.sampleRate = (uint32_t)hostSR; pk.blockFrames = hostBlock;
            pk.tempo = bpm; pk.ppq = ppq; pk.beatsPerBar = 4; pk.beatType = 4; pk.numEvents = evs.size();
            Pending p; p.arrive = nextHostBlockTime + netBase + jit(rng);
            p.bytes.resize(sizeof pk + evs.size() * sizeof(WireEvent));
            memcpy(p.bytes.data(), &pk, sizeof pk);
            if (!evs.empty()) memcpy(p.bytes.data() + sizeof pk, evs.data(), evs.size() * sizeof(WireEvent));
            net.push_back(p);
            hostFrame += hostBlock;
            nextHostBlockTime = hostFrame / hostSR;
        }
        // Rack picks up packets only at its block boundaries
        if (localFrame % rackBlock == 0) {
            for (auto& p : net) if (p.arrive <= tTrue && !p.bytes.empty()) {
                core.onPacket(p.bytes.data(), (int)p.bytes.size()); p.bytes.clear();
            }
        }
        core.step();
        if (core.gate[0] + core.gate[1] + core.gate[2] + core.gate[3] > 0 && core.retrig[0] + core.retrig[1] + core.retrig[2] + core.retrig[3] > 0 && lastGate == 0) noteRecv.push_back(tTrue);
        lastGate = (core.retrig[0] + core.retrig[1] + core.retrig[2] + core.retrig[3]) > 0;
        if (core.clock > 0 && lastClk == 0) clockTimes.push_back(tTrue);
        if (core.reset > 0 && lastRst == 0) resetTimes.push_back(tTrue);
        lastClk = core.clock; lastRst = core.reset;
        ++localFrame;
    }

    // Note latency stats
    auto stats = [](std::vector<double> v, const char* name) {
        if (v.empty()) { printf("%s: none\n", name); return; }
        double mn = 1e9, mx = -1e9, s = 0; for (double x : v) { mn = std::min(mn, x); mx = std::max(mx, x); s += x; }
        printf("%-28s n=%4zu  min=%7.3f ms  mean=%7.3f ms  max=%7.3f ms  spread=%6.3f ms\n", name, v.size(), mn * 1e3, s / v.size() * 1e3, mx * 1e3, (mx - mn) * 1e3);
    };
    std::vector<double> lat;
    for (size_t i = 0; i < std::min(noteSent.size(), noteRecv.size()); ++i) lat.push_back(noteRecv[i] - noteSent[i]);
    printf("net jitter %.1f ms, delay %.1f ms, rack block %d\n", netJitter * 1e3, delayMs, rackBlock);
    stats(lat, "note latency (vs ideal)");
    // Clock: compare against ideal 24ppqn grid after the first 2 s of running
    std::vector<double> clkErr, intervals;
    const double tick = 60.0 / bpm / 24;
    for (size_t i = 1; i < clockTimes.size(); ++i) if (clockTimes[i] > playStart + 2) {
        intervals.push_back(clockTimes[i] - clockTimes[i - 1] - tick);
        double k = std::round((clockTimes[i] - playStart - lat.empty() ? 0 : 0) / tick);
        (void)k;
    }
    for (double t : clockTimes) if (t > playStart + 2) {
        double rel = t - playStart; double k = std::round((rel - 0.003) / tick); clkErr.push_back(rel - k * tick);
    }
    stats(intervals, "clock interval error");
    stats(clkErr, "clock offset vs grid");
    printf("clock pulses: %zu (expected ~%d)  resets: %zu\n", clockTimes.size(), (int)((simLen / 1 - playStart) * bpm / 60 * 24), resetTimes.size());
    if (!resetTimes.empty()) printf("first reset at %.3f s, first clock at %.3f s\n", resetTimes[0], clockTimes.empty() ? -1 : clockTimes[0]);
}

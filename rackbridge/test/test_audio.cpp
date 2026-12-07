// Offline test of the audio return (RackBridgeAudio.hpp): Rack's ReturnFifo -> packets with
// network jitter and loss -> the plugin's ReturnPlayer at a different sample rate, with the
// two audio clocks drifting apart. Checks that the buffer settles at its target without
// running dry, that the drift is tracked, and that a 1 kHz tone comes out at the right pitch.
//   g++ -std=c++17 -O2 -I../common test_audio.cpp -o test_audio && ./test_audio
#include "RackBridgeAudio.hpp"
#include <cmath>
#include <cstdio>
#include <deque>
#include <random>
#include <vector>
using namespace rackbridge;

static bool run(double rackRate, double hostRate, double skewPpm, double jitterMs, double lossPct, double seconds) {
    static ReturnFifo fifo;      // big; keep off the stack
    static ReturnPlayer player;
    fifo.wr = 0; fifo.rd = 0; fifo.sentFrames = 0; fifo.seq = 0;
    player = ReturnPlayer();
    player.targetSec = 0.05;
    const uint32_t session = 1234 + (uint32_t)skewPpm;

    std::mt19937 rng(7);
    std::uniform_real_distribution<double> jit(0, jitterMs / 1000.0), u(0, 100);
    struct InFlight { double arrive; std::vector<uint8_t> data; };
    std::deque<InFlight> net;

    const double rackRateTrue = rackRate * (1 + skewPpm * 1e-6); // Rack's clock, in host seconds
    const int block = 128;
    double t = 0, rackFramesDue = 0;
    uint64_t rackFrame = 0;
    std::vector<float> L(block), R(block);
    // measurement over the last third
    const double measureFrom = seconds * 2 / 3;
    int crossings = 0; float prev = 0; double firstX = -1, lastX = -1;
    double maxFillErr = 0; uint64_t underrunsAtMeasure = 0;
    bool measuring = false;
    uint8_t pkt[MAX_PACKET_BYTES];

    while (t < seconds) {
        // Rack produces audio at its own (skewed) rate; the network thread sends whole packets
        rackFramesDue += block / hostRate * rackRateTrue;
        while (rackFramesDue >= 1) {
            const float s = 0.5f * (float)std::sin(2 * M_PI * 1000.0 * rackFrame / rackRate);
            fifo.push(s, -s);
            ++rackFrame; rackFramesDue -= 1;
        }
        int n;
        while ((n = fifo.popPacket(pkt, 1, session, (uint32_t)rackRate)) > 0) {
            if (u(rng) < lossPct) continue;
            net.push_back({t + 0.002 + jit(rng), std::vector<uint8_t>(pkt, pkt + n)});
        }
        // Deliver what has arrived (UDP may reorder slightly with jitter; deliver by arrival time)
        std::sort(net.begin(), net.end(), [](const InFlight& a, const InFlight& b) { return a.arrive < b.arrive; });
        while (!net.empty() && net.front().arrive <= t) {
            player.onPacket(net.front().data.data(), (int)net.front().data.size());
            net.pop_front();
        }
        player.render(L.data(), R.data(), block, hostRate);

        if (!measuring && t >= measureFrom) { measuring = true; underrunsAtMeasure = player.underruns; }
        if (measuring) {
            maxFillErr = std::max(maxFillErr, std::fabs(player.fillSec - player.targetSec));
            for (int i = 0; i < block; ++i) {
                const double ti = t + i / hostRate;
                if (prev < 0 && L[i] >= 0) {
                    ++crossings;
                    if (firstX < 0) firstX = ti;
                    lastX = ti;
                }
                prev = L[i];
            }
        }
        t += block / hostRate;
    }
    const double freq = crossings > 1 ? (crossings - 1) / (lastX - firstX) : 0;
    const double expect = 1000.0 * (1 + skewPpm * 1e-6);
    const bool ok = player.playing && player.underruns == underrunsAtMeasure && maxFillErr < 0.010
        // with packet loss, missing pieces are silent, so count cycles only roughly
        && std::fabs(freq - expect) < (lossPct > 0 ? expect * lossPct * 0.02 : 0.05)
        && std::fabs(player.ratioAdjust * 1e6 - skewPpm) < 0.5 * std::fabs(skewPpm) + 20;
    printf("%5.0f->%5.0f Hz skew %+5.0f ppm jitter %2.0f ms loss %.1f%%: freq %.3f (want %.3f) fill %.1f ms "
           "maxdev %.2f ms adjust %+.0f ppm underruns %llu (late %llu) gaps %llu  %s\n",
           rackRate, hostRate, skewPpm, jitterMs, lossPct, freq, expect, player.fillSec * 1000, maxFillErr * 1000,
           player.ratioAdjust * 1e6, (unsigned long long)player.underruns,
           (unsigned long long)(player.underruns - underrunsAtMeasure), (unsigned long long)player.gaps, ok ? "ok" : "FAIL");
    return ok;
}

int main() {
    bool ok = true;
    ok &= run(48000, 48000, 0, 0, 0, 30);
    ok &= run(48000, 44100, +150, 10, 0, 60);
    ok &= run(48000, 44100, -150, 10, 0, 60);
    ok &= run(44100, 48000, +300, 20, 0, 60);
    ok &= run(48000, 48000, +80, 15, 1.0, 60);   // 1% packet loss: gaps, but it keeps playing
    printf(ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}

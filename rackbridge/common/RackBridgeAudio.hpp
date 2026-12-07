// RackBridge audio return: Rack -> Ableton.
//
// Rack side (Receiver module)
//   ReturnFifo: the audio thread pushes one stereo frame per sample; the network thread
//   takes whole packets (AUDIO_FRAMES_PER_PACKET frames) and sends them as AUDIO packets to
//   the address the plugin's DATA packets come from.
//
// Plugin side (RackBridge Send)
//   PacketQueue carries the raw packets from the network thread to the audio thread.
//   ReturnPlayer (audio thread only) keeps a jitter buffer of the returned audio and plays
//   it at the host's sample rate. Rack's audio interface and the PC's run on different
//   clocks, so it resamples (cubic) at a ratio that is nudged to keep the buffer near its
//   target: the buffer neither drains nor grows, and the pitch stays put.
//
// No Rack or DPF dependency, so it can be tested offline (test/test_audio.cpp).

#pragma once
#include "RackBridgeProtocol.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace rackbridge {

// Single-producer / single-consumer queue of raw UDP payloads (network thread -> audio thread).
template <int N>
struct PacketQueue {
    struct Slot { int len; uint8_t data[MAX_PACKET_BYTES]; };
    Slot slots[N];
    std::atomic<uint32_t> wr{0}, rd{0};

    bool push(const uint8_t* d, int len) {
        const uint32_t w = wr.load(std::memory_order_relaxed);
        if (w - rd.load(std::memory_order_acquire) >= (uint32_t)N) return false;
        Slot& s = slots[w % N];
        s.len = std::min<int>(len, (int)MAX_PACKET_BYTES);
        std::memcpy(s.data, d, s.len);
        wr.store(w + 1, std::memory_order_release);
        return true;
    }
    Slot* peek() {
        const uint32_t r = rd.load(std::memory_order_relaxed);
        if (r == wr.load(std::memory_order_acquire)) return nullptr;
        return &slots[r % N];
    }
    void pop() { rd.store(rd.load(std::memory_order_relaxed) + 1, std::memory_order_release); }
};

inline int16_t toS16(float x) {
    x = std::max(-1.f, std::min(1.f, x));
    return (int16_t)std::lrint(x * 32767.f);
}

// ---- Rack side ----------------------------------------------------------------------------

struct ReturnFifo {
    static constexpr uint32_t N = 1 << 14; // frames (0.34 s at 48 kHz)
    int16_t buf[N * 2];
    std::atomic<uint32_t> wr{0}, rd{0};
    uint64_t sentFrames = 0;               // network thread only
    uint32_t seq = 0;                      // network thread only

    // Audio thread. Samples are -1..1 (Rack: voltage / 10).
    void push(float l, float r) {
        const uint32_t w = wr.load(std::memory_order_relaxed);
        if (w - rd.load(std::memory_order_acquire) >= N) return; // network thread stalled: drop
        buf[(w % N) * 2] = toS16(l);
        buf[(w % N) * 2 + 1] = toS16(r);
        wr.store(w + 1, std::memory_order_release);
    }

    // Network thread. Builds the next packet if a whole one is waiting; returns its length or 0.
    int popPacket(uint8_t* out, uint8_t stream, uint32_t session, uint32_t sampleRate) {
        const uint32_t r = rd.load(std::memory_order_relaxed);
        if (wr.load(std::memory_order_acquire) - r < (uint32_t)AUDIO_FRAMES_PER_PACKET) return 0;
        AudioPacket pk{};
        initHeader(pk.hdr, PKT_AUDIO, stream, session, seq++);
        pk.rackFrame = sentFrames;
        pk.sampleRate = sampleRate;
        pk.frames = AUDIO_FRAMES_PER_PACKET;
        pk.channels = 2;
        pk.format = AUDIO_FORMAT_S16;
        std::memcpy(out, &pk, sizeof pk);
        int16_t* s = (int16_t*)(out + sizeof pk);
        for (int i = 0; i < AUDIO_FRAMES_PER_PACKET; ++i) {
            const uint32_t k = ((r + i) % N) * 2;
            s[i * 2] = buf[k];
            s[i * 2 + 1] = buf[k + 1];
        }
        rd.store(r + AUDIO_FRAMES_PER_PACKET, std::memory_order_release);
        sentFrames += AUDIO_FRAMES_PER_PACKET;
        return (int)(sizeof pk + AUDIO_FRAMES_PER_PACKET * 4);
    }

    // Network thread: throw away what's waiting (nobody to send it to).
    void discard() {
        const uint32_t w = wr.load(std::memory_order_acquire);
        const uint32_t r = rd.load(std::memory_order_relaxed);
        const uint32_t whole = (w - r) / AUDIO_FRAMES_PER_PACKET * AUDIO_FRAMES_PER_PACKET;
        rd.store(r + whole, std::memory_order_release);
        sentFrames += whole;
    }
};

// ---- Plugin side --------------------------------------------------------------------------

struct ReturnPlayer {
    double targetSec = 0.05;   // jitter buffer: how far behind the newest audio we play

    // ---- diagnostics ----
    bool   active = false;     // audio arrived recently
    bool   playing = false;    // buffer primed and playing
    double fillSec = 0;        // smoothed buffer level
    double ratioAdjust = 0;    // drift correction currently applied
    uint64_t underruns = 0, gaps = 0, late = 0, resets = 0;

    void reset() {
        writeFrame = 0;
        readPos = 0;
        playing = false;
        fillAvg = -1;
        ratioAdjust = 0;
        std::memset(ringL, 0, sizeof ringL);
        std::memset(ringR, 0, sizeof ringR);
        ++resets;
    }

    // Audio thread. One raw AUDIO packet.
    void onPacket(const uint8_t* buf, int len) {
        if (len < (int)sizeof(AudioPacket)) return;
        AudioPacket pk;
        std::memcpy(&pk, buf, sizeof pk);
        if (pk.hdr.type != PKT_AUDIO || pk.format != AUDIO_FORMAT_S16 || pk.channels != 2 || pk.sampleRate == 0) return;
        const int frames = std::min<int>(pk.frames, (len - (int)sizeof pk) / 4);
        if (frames <= 0) return;

        if (pk.hdr.session != session || pk.sampleRate != srcRate) {
            session = pk.hdr.session;
            srcRate = pk.sampleRate;
            reset();
            base = pk.rackFrame;
        }
        // Each packet goes to its own place in the ring, so packets that arrive out of order
        // still land where they belong. A missing packet leaves silence until it turns up.
        const int64_t start = (int64_t)(pk.rackFrame - base);
        const int64_t end = start + frames;
        if (start < 0 || end <= (int64_t)readPos - 2) { ++late; return; } // too late to play
        if (start - writeFrame > RING / 2) {                              // a jump: start over
            reset();
            base = pk.rackFrame;
            receive(buf, sizeof pk, 0, frames);
            return;
        }
        receive(buf, sizeof pk, start, frames);
        sinceLastPacket = 0;
        active = true;
        // Far too much waiting (a long stall on the host side): jump to the target
        if (playing && writeFrame - readPos > RING - 4 * AUDIO_FRAMES_PER_PACKET)
            readPos = (double)writeFrame - targetFrames();
    }

    // Audio thread. Fills n frames at the host's sample rate.
    void render(float* outL, float* outR, int n, double hostRate) {
        sinceLastPacket += n / hostRate;
        if (sinceLastPacket > 0.5) { active = false; playing = false; }
        const double target = targetFrames();
        double fill = (double)writeFrame - readPos;

        if (!playing) {
            if (active && fill >= target) {
                playing = true;
                readPos = (double)writeFrame - target;
                fill = target;
                fillAvg = target;
            }
            else {
                std::fill(outL, outL + n, 0.f);
                std::fill(outR, outR + n, 0.f);
                fillSec = std::max(0.0, fill) / srcRate;
                return;
            }
        }

        // Drift control: smooth the buffer level over about 2 s and steer the ratio
        // (at most 0.2 %) so it stays at the target.
        const double a = std::min(1.0, (n / hostRate) / 2.0);
        fillAvg += a * (fill - fillAvg);
        if (fillAvg > target + 0.25 * srcRate) {          // way behind: catch up at once
            readPos = (double)writeFrame - target;
            fillAvg = target;
        }
        const double errSec = (fillAvg - target) / srcRate;
        ratioAdjust = std::max(-0.002, std::min(0.002, errSec * 0.2));
        fillSec = fillAvg / srcRate;
        const double step = srcRate / hostRate * (1.0 + ratioAdjust);

        for (int i = 0; i < n; ++i) {
            if (readPos + 2.0 >= (double)writeFrame) {      // ran dry: silence until refilled
                playing = false;
                ++underruns;
                std::fill(outL + i, outL + n, 0.f);
                std::fill(outR + i, outR + n, 0.f);
                return;
            }
            const int64_t i0 = (int64_t)std::floor(readPos);
            const float t = (float)(readPos - (double)i0);
            outL[i] = cubic(ringL, i0, t);
            outR[i] = cubic(ringR, i0, t);
            readPos += step;
        }
    }

private:
    static constexpr int64_t RING = 1 << 15;  // frames (0.68 s at 48 kHz)
    float ringL[RING] = {}, ringR[RING] = {};
    int64_t writeFrame = 0;   // frames written so far
    double  readPos = 0;      // fractional frame index being played
    uint64_t base = 0;        // rackFrame of ring frame 0 (set when a stream starts)
    uint32_t session = 0;
    uint32_t srcRate = 48000;
    double  fillAvg = -1;
    double  sinceLastPacket = 100;

    double targetFrames() const { return std::max(0.005, targetSec) * srcRate; }

    void receive(const uint8_t* buf, size_t headerLen, int64_t start, int frames) {
        if (start > writeFrame) {             // a hole before this packet: silence for now
            for (int64_t f = writeFrame; f < start; ++f) {
                ringL[f & (RING - 1)] = 0.f;
                ringR[f & (RING - 1)] = 0.f;
            }
            ++gaps;
        }
        const int16_t* s = (const int16_t*)(buf + headerLen);
        for (int i = 0; i < frames; ++i) {
            int16_t l, r;
            std::memcpy(&l, s + i * 2, 2);
            std::memcpy(&r, s + i * 2 + 1, 2);
            ringL[(start + i) & (RING - 1)] = l / 32768.f;
            ringR[(start + i) & (RING - 1)] = r / 32768.f;
        }
        writeFrame = std::max(writeFrame, start + frames);
        sinceLastPacket = 0;
        active = true;
    }

    // 4-point cubic Hermite between frames i0 and i0 + 1
    static float cubic(const float* ring, int64_t i0, float t) {
        const float y0 = ring[(i0 - 1) & (RING - 1)], y1 = ring[i0 & (RING - 1)];
        const float y2 = ring[(i0 + 1) & (RING - 1)], y3 = ring[(i0 + 2) & (RING - 1)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }
};

} // namespace rackbridge

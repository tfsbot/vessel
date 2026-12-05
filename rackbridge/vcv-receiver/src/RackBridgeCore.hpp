// RackBridge receiver core: turns RackBridge DATA packets into per-sample CV/gate/clock values.
// No VCV Rack dependency, so it can be tested offline. Runs entirely on the audio thread.
//
// Timing model
//   Every packet carries the sender's running frame counter (hostFrame). For each packet we compute
//   offset = localArrivalTime - hostTime. The minimum offset over a sliding ~2 s window is the
//   "fastest path" mapping between the two clocks; it tracks slow drift and ignores late packets.
//   An event at host time h plays locally at   h + minOffset + delay.
//   delay = 0 means "as soon as possible": late packets play immediately, keeping the relative
//   spacing of the events inside them. A few ms of delay trades latency for jitter-free timing.
//
// Clock
//   Clock pulses are generated locally from tempo and a running quarter-note phase; packets only
//   nudge that phase (or hard-reset it on start / loop / relocate). The clock therefore stays
//   smooth even when packets arrive in bursts.

#pragma once
#include "RackBridgeProtocol.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace rackbridge {

template <typename T, int N>
struct Ring {
    T buf[N];
    int head = 0, count = 0;
    bool push(const T& v) { if (count == N) return false; buf[(head + count) % N] = v; ++count; return true; }
    bool empty() const { return count == 0; }
    T& front() { return buf[head]; }
    void pop() { head = (head + 1) % N; --count; }
    void clear() { head = count = 0; }
};

struct Core {
    // ---- configuration (set from the module's params) ----
    int    ppqn = 24;          // clock pulses per quarter note
    double delaySec = 0.0;     // jitter buffer
    int    polyChannels = 8;   // 1..16
    int    midiChannel = 0;    // 0 = omni, 1..16
    double pulseSec = 0.005;   // trigger length

    // ---- outputs, read after each step() ----
    float voct[16] = {}, gate[16] = {}, vel[16] = {}, retrig[16] = {};
    float pitchBend = 0.f, modWheel = 0.f, aftertouch = 0.f;
    float clock = 0.f, bar = 0.f, reset = 0.f, run = 0.f, bpmCv = 0.f;
    bool  linked = false;
    bool  midiActivity = false; // set when a MIDI event fires; caller clears

    // ---- diagnostics ----
    double lastLatenessSec = 0.0;
    double tempo = 120.0;
    double phase = 0.0;        // quarter notes

    void setSampleRate(double sr) { sampleRate = sr; }

    // Feed one raw UDP payload. Must be called on the audio thread, before step() for this sample.
    void onPacket(const uint8_t* buf, int len) {
        if (len < (int)sizeof(DataPacket)) return;
        DataPacket pk;
        std::memcpy(&pk, buf, sizeof pk);
        if (pk.hdr.type != PKT_DATA || pk.sampleRate == 0) return;
        const int n = std::min<int>(pk.numEvents, (len - (int)sizeof pk) / (int)sizeof(WireEvent));

        const double now = localNow();
        const double h = (double)pk.hostFrame / pk.sampleRate;
        const double off = now - h;

        if (pk.hdr.session != session) {
            // New sender instance (or first contact): restart clock mapping.
            session = pk.hdr.session;
            winMin[0] = winMin[1] = off;
            winStart = now;
            events.clear();
            anchors.clear();
        }
        else if (now - winStart > 1.0) {
            winMin[1] = winMin[0];
            winMin[0] = off;
            winStart = now;
        }
        else {
            winMin[0] = std::min(winMin[0], off);
        }
        const double d = std::min(winMin[0], winMin[1]);

        double base = h + d + delaySec;
        const double lateness = std::max(0.0, now - base);
        base += lateness;
        lastLatenessSec = lateness;
        lastPacketTime = now;

        if (!(pk.hdr.flags & FLAG_CONTINUATION)) {
            Anchor a;
            a.t = base;
            a.ppq = pk.ppq;
            a.tempo = pk.tempo;
            a.quartersPerBar = pk.beatType > 0 ? pk.beatsPerBar * 4.0 / pk.beatType : 4.0;
            a.playing = pk.hdr.flags & FLAG_PLAYING;
            a.posValid = pk.hdr.flags & FLAG_POSITION_VALID;
            if (!anchors.push(a)) { anchors.pop(); anchors.push(a); }
        }

        const uint8_t* p = buf + sizeof pk;
        for (int i = 0; i < n; ++i, p += sizeof(WireEvent)) {
            WireEvent w;
            std::memcpy(&w, p, sizeof w);
            Event e;
            e.t = base + (double)w.offset / pk.sampleRate;
            std::memcpy(e.d, w.data, 3);
            events.push(e); // if full (absurd burst), drop
        }
    }

    // Advance one sample.
    void step() {
        const double now = localNow();
        const double dt = 1.0 / sampleRate;

        // Link timeout
        const bool wasLinked = linked;
        linked = (now - lastPacketTime) < 1.0;
        if (wasLinked && !linked) panic();

        // Transport anchors due now
        while (!anchors.empty() && anchors.front().t <= now) {
            applyAnchor(anchors.front(), now);
            anchors.pop();
        }
        // MIDI events due now
        while (!events.empty() && events.front().t <= now) {
            handleMidi(events.front().d);
            events.pop();
            midiActivity = true;
        }

        // Clock
        if (running) {
            phase += tempo / 60.0 * dt;
            const int64_t tick = (int64_t)std::floor(phase * ppqn + 1e-9);
            if (tick > lastTick) {
                lastTick = tick;
                clockTimer = std::min(pulseSec, 0.5 * 60.0 / (tempo * ppqn));
            }
            const int64_t barIdx = (int64_t)std::floor(phase / quartersPerBar + 1e-9);
            if (barIdx > lastBar) {
                lastBar = barIdx;
                barTimer = pulseSec;
            }
        }

        clock = clockTimer > 0 ? 10.f : 0.f;
        bar = barTimer > 0 ? 10.f : 0.f;
        reset = resetTimer > 0 ? 10.f : 0.f;
        run = running ? 10.f : 0.f;
        bpmCv = (float)std::log2(tempo / 120.0);
        clockTimer -= dt; barTimer -= dt; resetTimer -= dt;
        for (int v = 0; v < 16; ++v) {
            retrig[v] = retrigTimer[v] > 0 ? 10.f : 0.f;
            retrigTimer[v] -= dt;
        }

        ++frame;
    }

    void panic() {
        for (int v = 0; v < 16; ++v) { gate[v] = 0.f; voices[v].note = -1; voices[v].held = false; }
        sustain = false;
        running = false;
    }

private:
    struct Event { double t; uint8_t d[3]; };
    struct Anchor { double t, ppq, tempo, quartersPerBar; bool playing, posValid; };
    struct Voice { int note = -1; bool held = false; bool sustained = false; uint64_t age = 0; };

    double localNow() const { return (double)frame / sampleRate; }

    void hardSetPhase(double p, bool fireReset) {
        phase = p;
        // If we landed less than half a tick past a grid line (e.g. transport start), fire that tick now.
        lastTick = (int64_t)std::floor(phase * ppqn - 0.5);
        lastBar  = (int64_t)std::floor(phase / quartersPerBar - 0.5 / ppqn / quartersPerBar);
        if (fireReset) resetTimer = pulseSec;
    }

    void applyAnchor(const Anchor& a, double now) {
        tempo = std::max(1.0, a.tempo);
        quartersPerBar = std::max(0.25, a.quartersPerBar);
        const double target = a.ppq + (now - a.t) * tempo / 60.0;
        if (!a.playing) {
            running = false;
            if (a.posValid) phase = target;
            return;
        }
        if (!running) {
            running = true;
            hardSetPhase(a.posValid ? target : phase, true);
            return;
        }
        if (!a.posValid) return;
        const double err = target - phase;
        if (std::fabs(err) > 0.25) {
            hardSetPhase(target, true);       // loop wrap or relocate
        }
        else {
            phase += 0.05 * err;              // gentle phase lock; tempo is already exact
        }
    }

    int allocVoice(int note) {
        const int n = std::max(1, std::min(16, polyChannels));
        for (int v = 0; v < n; ++v) if (voices[v].note == note) return v;                       // same note
        int best = -1;
        for (int k = 0; k < n; ++k) {                                                             // free voice, round-robin
            const int v = (rotate + k) % n;
            if (!voices[v].held && !voices[v].sustained) { best = v; break; }
        }
        if (best < 0) {                                                                           // steal oldest
            best = 0;
            for (int v = 1; v < n; ++v) if (voices[v].age < voices[best].age) best = v;
        }
        rotate = (best + 1) % n;
        return best;
    }

    void handleMidi(const uint8_t* d) {
        const uint8_t status = d[0] & 0xF0;
        const int ch = (d[0] & 0x0F) + 1;
        if (midiChannel != 0 && ch != midiChannel) return;
        switch (status) {
        case 0x90:
            if (d[2] > 0) {
                const int v = allocVoice(d[1]);
                voices[v].note = d[1];
                voices[v].held = true;
                voices[v].sustained = false;
                voices[v].age = ++ageCounter;
                voct[v] = (d[1] - 60) / 12.f;
                vel[v] = d[2] / 127.f * 10.f;
                gate[v] = 10.f;
                retrigTimer[v] = pulseSec;
                break;
            }
            [[fallthrough]]; // note-on with velocity 0 is note-off
        case 0x80:
            for (int v = 0; v < 16; ++v) {
                if (voices[v].note == d[1] && voices[v].held) {
                    voices[v].held = false;
                    if (sustain) voices[v].sustained = true;
                    else gate[v] = 0.f;
                }
            }
            break;
        case 0xB0:
            if (d[1] == 1) modWheel = d[2] / 127.f * 10.f;
            else if (d[1] == 64) {
                sustain = d[2] >= 64;
                if (!sustain)
                    for (int v = 0; v < 16; ++v)
                        if (voices[v].sustained) { voices[v].sustained = false; gate[v] = 0.f; }
            }
            else if (d[1] == 120 || d[1] == 123) {
                for (int v = 0; v < 16; ++v) { gate[v] = 0.f; voices[v].held = voices[v].sustained = false; }
            }
            break;
        case 0xD0:
            aftertouch = d[1] / 127.f * 10.f;
            break;
        case 0xE0: {
            const int bend = ((d[2] << 7) | d[1]) - 8192;
            pitchBend = bend / 8192.f * 5.f;
            break;
        }
        default: break;
        }
    }

    double sampleRate = 48000.0;
    int64_t frame = 0;

    uint32_t session = 0;
    double winMin[2] = {0, 0};
    double winStart = 0;
    double lastPacketTime = -100.0;

    Ring<Event, 4096> events;
    Ring<Anchor, 512> anchors;

    bool running = false;
    int64_t lastTick = 0, lastBar = 0;
    double quartersPerBar = 4.0;
    double clockTimer = 0, barTimer = 0, resetTimer = 0;
    double retrigTimer[16] = {};

    Voice voices[16];
    int rotate = 0;
    uint64_t ageCounter = 0;
    bool sustain = false;
};

} // namespace rackbridge

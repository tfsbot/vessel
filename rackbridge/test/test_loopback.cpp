// Real-socket test: discovery by broadcast, HELLO reply, then DATA packets into the receiver Core.
#include "RackBridgeProtocol.hpp"
#include "RackBridgeSocket.hpp"
#include "../vcv-receiver/src/RackBridgeCore.hpp"
#include <thread>
#include <atomic>
#include <cstdio>
using namespace rackbridge;

int main() {
    const uint8_t stream = 3;
    const uint16_t port = BASE_PORT + stream - 1;
    std::atomic<bool> run{true};
    std::atomic<int> dataPackets{0};
    Core core; core.setSampleRate(48000);

    // Receiver side (same logic as the Rack module's network thread)
    std::thread rx([&] {
        UdpSocket s; s.open();
        if (!s.bind(port)) { printf("bind failed\n"); return; }
        s.setRecvTimeoutMs(50);
        uint8_t buf[MAX_PACKET_BYTES + 64];
        while (run) {
            Endpoint from; int n = s.recvFrom(buf, sizeof buf, from);
            if (n <= 0 || !validHeader(buf, n, stream)) continue;
            PacketHeader h; memcpy(&h, buf, sizeof h);
            if (h.type == PKT_QUERY) {
                HelloPacket hello{}; initHeader(hello.hdr, PKT_HELLO, stream, h.session, 0);
                snprintf(hello.name, sizeof hello.name, "test-rx");
                s.sendTo(&hello, sizeof hello, from);
                printf("rx: QUERY from %u.%u.%u.%u:%u -> HELLO\n", from.ip>>24, (from.ip>>16)&255, (from.ip>>8)&255, from.ip&255, from.port);
            } else if (h.type == PKT_DATA) {
                core.onPacket(buf, n); ++dataPackets;
                for (int i = 0; i < 64; ++i) core.step();
            }
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Sender side: discover (try broadcast, fall back to loopback since containers often drop broadcast)
    UdpSocket tx; tx.open(); tx.setRecvTimeoutMs(200);
    Endpoint target;
    for (uint32_t dstIp : {0xFFFFFFFFu, 0x7F000001u}) {
        PacketHeader q; initHeader(q, PKT_QUERY, stream, 42, 0);
        int r = tx.sendTo(&q, sizeof q, Endpoint{dstIp, port});
        uint8_t buf[256]; Endpoint from;
        int n = tx.recvFrom(buf, sizeof buf, from);
        printf("tx: query to %s sent=%d reply=%d\n", dstIp == 0xFFFFFFFFu ? "broadcast" : "127.0.0.1", r, n);
        if (n > 0 && validHeader(buf, n, stream)) { target = from; target.port = port; break; }
    }
    if (!target.valid()) { printf("FAIL: no receiver found\n"); run = false; rx.join(); return 1; }

    // Send 100 blocks: transport playing at 120 BPM, a note-on in block 10
    uint64_t hostFrame = 0;
    for (int b = 0; b < 100; ++b) {
        uint8_t buf[MAX_PACKET_BYTES];
        DataPacket pk{}; initHeader(pk.hdr, PKT_DATA, stream, 42, b, FLAG_PLAYING | FLAG_POSITION_VALID);
        pk.hostFrame = hostFrame; pk.sampleRate = 48000; pk.blockFrames = 64; pk.tempo = 120;
        pk.ppq = hostFrame / 48000.0 * 2; pk.beatsPerBar = 4; pk.beatType = 4;
        WireEvent e{10, 3, {0x90, 72, 127}};
        pk.numEvents = (b == 10);
        memcpy(buf, &pk, sizeof pk); memcpy(buf + sizeof pk, &e, sizeof e);
        tx.sendTo(buf, sizeof pk + pk.numEvents * sizeof e, target);
        hostFrame += 64;
        std::this_thread::sleep_for(std::chrono::microseconds(1333));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    run = false; rx.join();
    printf("data packets received: %d/100\n", dataPackets.load());
    printf("linked=%d run=%.0fV tempo=%.1f gate0=%.0fV voct0=%.3fV vel0=%.1fV phase=%.3f q\n",
           core.linked, core.run, core.tempo, core.gate[0], core.voct[0], core.vel[0], core.phase);
    bool ok = dataPackets == 100 && core.gate[0] == 10.f && std::fabs(core.voct[0] - 1.f) < 1e-6 && core.run == 10.f;
    printf(ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}

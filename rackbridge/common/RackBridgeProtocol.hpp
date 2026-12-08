// RackBridge wire protocol — shared by the VST3 sender and the VCV Rack receiver.
//
// Transport: UDP. Receiver for stream N (1..16) listens on port BASE_PORT + N - 1.
// All multi-byte fields are little-endian (x86-64 Windows and arm64 Linux both are).
//
//  Sender (plugin)                         Receiver (VCV module)
//  ---------------                         ---------------------
//  QUERY  --broadcast or manual IP-->      replies HELLO (unicast, back to the sender's address):
//                                          its hostname and the Touch Panel's port
//  DATA   --unicast, one per audio block-> transport + MIDI events, sample-stamped
//         <-- AUDIO, back to the address   audio from the Receiver's RET inputs, for the
//             the DATA came from --         plugin to play on its track (optional)
//
// The plugin also connects to the Touch Panel page's WebSocket (TCP, touchPort) as one more
// touch screen: it gets the layout and values, and sends "s <handle> <value>" changes.
//
// One DATA packet is sent for every host audio block, even with no MIDI, so the receiver
// always has fresh tempo/position anchors for its clock.

#pragma once
#include <cstdint>
#include <cstring>

namespace rackbridge {

static constexpr uint16_t BASE_PORT        = 47000;
static constexpr uint32_t MAGIC            = 0x31424B52; // "RKB1" little-endian
static constexpr uint8_t  PROTOCOL_VERSION = 1;
static constexpr int      MAX_EVENTS_PER_PACKET = 200;   // keeps packets under ~1.3 kB (no IP fragmentation)

enum PacketType : uint8_t {
    PKT_DATA  = 1,
    PKT_QUERY = 2,
    PKT_HELLO = 3,
    PKT_AUDIO = 4, // receiver -> plugin
};

enum PacketFlags : uint8_t {
    FLAG_PLAYING        = 1 << 0,
    FLAG_POSITION_VALID = 1 << 1,
    FLAG_CONTINUATION   = 1 << 2, // extra events for a block that overflowed MAX_EVENTS_PER_PACKET
};

#pragma pack(push, 1)
struct PacketHeader {
    uint32_t magic;
    uint8_t  version;
    uint8_t  type;
    uint8_t  stream;      // 1..16
    uint8_t  flags;
    uint32_t session;     // random per plugin activation; receiver resets sync when it changes
    uint32_t seq;
};

struct DataPacket {
    PacketHeader hdr;
    uint64_t hostFrame;   // monotonic count of frames the plugin has processed (not transport position)
    uint32_t sampleRate;  // host sample rate
    uint32_t blockFrames; // frames in this host block
    double   tempo;       // quarter notes per minute
    double   ppq;         // transport position in quarter notes at the first frame of the block
    float    beatsPerBar;
    float    beatType;
    uint16_t numEvents;
    uint16_t reserved;
    // followed by numEvents * WireEvent
};

struct WireEvent {
    uint16_t offset;      // frame offset within the host block
    uint8_t  size;        // 1..3
    uint8_t  data[3];
};

struct HelloPacket {
    PacketHeader hdr;
    char name[32];        // the Pi's hostname, e.g. "vessel"
    uint16_t touchPort;   // TCP port of the Touch Panel page, 0 = no Touch Panel in the patch.
                          // Missing from receivers before 2.2 (their HELLO is 48 bytes).
    uint16_t reserved;
};

// Audio returned from Rack to the plugin. hdr.session is random per Receiver module;
// hdr.seq counts packets.
struct AudioPacket {
    PacketHeader hdr;
    uint64_t rackFrame;   // index of the first frame in this return stream
    uint32_t sampleRate;  // Rack's engine sample rate
    uint16_t frames;      // frames in this packet
    uint8_t  channels;    // 2
    uint8_t  format;      // AUDIO_FORMAT_S16: 16-bit signed, interleaved
    // followed by frames * channels samples
};
#pragma pack(pop)

static constexpr uint8_t AUDIO_FORMAT_S16 = 1;
static constexpr int AUDIO_FRAMES_PER_PACKET = 256; // 5.3 ms at 48 kHz; 1056-byte packets
static_assert(sizeof(AudioPacket) == 32, "audio layout");
static_assert(sizeof(HelloPacket) == 52, "hello layout");
static constexpr size_t HELLO_V1_BYTES = 48;   // a HELLO without touchPort

static_assert(sizeof(PacketHeader) == 16, "header layout");
static_assert(sizeof(WireEvent) == 6, "event layout");
static_assert(sizeof(DataPacket) == 16 + 8 + 4 + 4 + 8 + 8 + 4 + 4 + 2 + 2, "data layout");

static constexpr size_t MAX_PACKET_BYTES = sizeof(DataPacket) + MAX_EVENTS_PER_PACKET * sizeof(WireEvent);
static_assert(sizeof(AudioPacket) + AUDIO_FRAMES_PER_PACKET * 2 * 2 <= MAX_PACKET_BYTES, "audio packet size");

inline void initHeader(PacketHeader& h, PacketType type, uint8_t stream, uint32_t session, uint32_t seq, uint8_t flags = 0) {
    h.magic = MAGIC;
    h.version = PROTOCOL_VERSION;
    h.type = type;
    h.stream = stream;
    h.flags = flags;
    h.session = session;
    h.seq = seq;
}

inline bool validHeader(const void* buf, size_t len, uint8_t stream) {
    if (len < sizeof(PacketHeader)) return false;
    PacketHeader h;
    std::memcpy(&h, buf, sizeof h);
    return h.magic == MAGIC && h.version == PROTOCOL_VERSION && h.stream == stream;
}

} // namespace rackbridge

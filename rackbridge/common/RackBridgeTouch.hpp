// RackBridge touch link: the plugin's connection to a Touch Panel page in VCV Rack.
//
// The Touch Panel module serves its page over HTTP + WebSocket (vcv-receiver/src/TouchServer).
// The plugin connects to the same WebSocket as one more touch screen:
//   server -> client  {"t":"layout",...}  the controls (slot i, type, page, grid box, label, colour, maps)
//                     {"t":"values","v":[[handle, value 0..1, "text"], ...]}  for mapped handles
//   client -> server  "s <handle> <value>"  (several joined with ';')
//
// Handles are fixed slots: control slot i uses handle 2i (its value, or X of an XY pad) and 2i+1
// (Y). The plugin exposes one automatable parameter per handle.
//
// Header-only, no dependencies beyond the OS sockets, so it builds into the VST (Windows) and
// the Linux tests.
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <sys/socket.h>
  #include <sys/select.h>
  #include <netinet/in.h>
  #include <netinet/tcp.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
#endif

namespace rackbridge {

static constexpr int TOUCH_SLOTS = 48;               // TouchPanel.cpp MAX_CONTROLS
static constexpr int TOUCH_HANDLES = TOUCH_SLOTS * 2;
static constexpr uint16_t TOUCH_DEFAULT_PORT = 9080; // receivers before 2.2 don't say

inline double touchNow() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// ------------------------------------------------------------------------------------------
// Minimal JSON reader (enough for the Touch Panel's messages)

struct Json {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    double num = 0;
    bool b = false;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* get(const char* key) const {
        for (auto& kv : obj) if (kv.first == key) return &kv.second;
        return nullptr;
    }
    double getNum(const char* key, double def = 0) const { const Json* j = get(key); return j && j->type == NUM ? j->num : def; }
    std::string getStr(const char* key, const std::string& def = "") const { const Json* j = get(key); return j && j->type == STR ? j->str : def; }

    static bool parse(const std::string& s, Json& out) {
        size_t i = 0;
        if (!value(s, i, out, 0)) return false;
        ws(s, i);
        return i == s.size();
    }

private:
    static void ws(const std::string& s, size_t& i) { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i; }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | (c >> 6)); o += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o += char(0xE0 | (c >> 12)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
        else { o += char(0xF0 | (c >> 18)); o += char(0x80 | ((c >> 12) & 0x3F)); o += char(0x80 | ((c >> 6) & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    }
    static bool hex4(const std::string& s, size_t& i, uint32_t& c) {
        if (i + 4 > s.size()) return false;
        c = 0;
        for (int k = 0; k < 4; ++k) {
            const char h = s[i++];
            c <<= 4;
            if (h >= '0' && h <= '9') c |= uint32_t(h - '0');
            else if (h >= 'a' && h <= 'f') c |= uint32_t(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') c |= uint32_t(h - 'A' + 10);
            else return false;
        }
        return true;
    }
    static bool string(const std::string& s, size_t& i, std::string& o) {
        if (s[i] != '"') return false;
        ++i;
        while (i < s.size()) {
            const char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) return false;
            const char e = s[i++];
            switch (e) {
            case '"': o += '"'; break;
            case '\\': o += '\\'; break;
            case '/': o += '/'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 'u': {
                uint32_t c1;
                if (!hex4(s, i, c1)) return false;
                if (c1 >= 0xD800 && c1 < 0xDC00 && i + 6 <= s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                    i += 2;
                    uint32_t c2;
                    if (!hex4(s, i, c2)) return false;
                    c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                }
                utf8(o, c1);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    static bool value(const std::string& s, size_t& i, Json& o, int depth) {
        if (depth > 32) return false;
        ws(s, i);
        if (i >= s.size()) return false;
        const char c = s[i];
        if (c == '{') {
            o.type = OBJ;
            ++i; ws(s, i);
            if (i < s.size() && s[i] == '}') { ++i; return true; }
            while (i < s.size()) {
                ws(s, i);
                std::string key;
                if (i >= s.size() || !string(s, i, key)) return false;
                ws(s, i);
                if (i >= s.size() || s[i] != ':') return false;
                ++i;
                o.obj.emplace_back(key, Json());
                if (!value(s, i, o.obj.back().second, depth + 1)) return false;
                ws(s, i);
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == '}') { ++i; return true; }
                return false;
            }
            return false;
        }
        if (c == '[') {
            o.type = ARR;
            ++i; ws(s, i);
            if (i < s.size() && s[i] == ']') { ++i; return true; }
            while (i < s.size()) {
                o.arr.emplace_back();
                if (!value(s, i, o.arr.back(), depth + 1)) return false;
                ws(s, i);
                if (i < s.size() && s[i] == ',') { ++i; continue; }
                if (i < s.size() && s[i] == ']') { ++i; return true; }
                return false;
            }
            return false;
        }
        if (c == '"') { o.type = STR; return string(s, i, o.str); }
        if (s.compare(i, 4, "true") == 0) { o.type = BOOL; o.b = true; i += 4; return true; }
        if (s.compare(i, 5, "false") == 0) { o.type = BOOL; o.b = false; i += 5; return true; }
        if (s.compare(i, 4, "null") == 0) { o.type = NUL; i += 4; return true; }
        const char* start = s.c_str() + i;
        char* end = nullptr;
        const double d = std::strtod(start, &end);
        if (end == start) return false;
        o.type = NUM; o.num = d;
        i += size_t(end - start);
        return true;
    }
};

// ------------------------------------------------------------------------------------------
// The layout as the plugin's window draws it

struct TouchControl {
    int slot = 0;
    std::string type;          // fader, knob, button, toggle, xy
    int page = 0, x = 0, y = 0, w = 1, h = 1;
    std::string label;
    uint32_t color = 0x4f8cff; // 0xRRGGBB
    int handles[2] = {-1, -1}; // -1 = that slot isn't mapped to a Rack parameter
    std::string names[2];      // "Module › Param"
    int numHandles = 1;        // 2 for an XY pad
};

struct TouchLayout {
    int cols = 8, rows = 4;
    std::vector<std::string> pages;
    std::vector<TouchControl> controls;
};

inline uint32_t parseHexColor(const std::string& s) {
    if (s.size() == 7 && s[0] == '#') return (uint32_t)std::strtoul(s.c_str() + 1, nullptr, 16);
    return 0x4f8cff;
}

inline bool parseLayout(const Json& j, TouchLayout& out) {
    if (j.getStr("t") != "layout") return false;
    out = TouchLayout();
    out.cols = std::max(1, (int)j.getNum("cols", 8));
    out.rows = std::max(1, (int)j.getNum("rows", 4));
    if (const Json* p = j.get("pages")) for (auto& e : p->arr) if (e.type == Json::STR) out.pages.push_back(e.str);
    if (out.pages.empty()) out.pages.push_back("Main");
    if (const Json* cs = j.get("controls")) {
        for (auto& c : cs->arr) {
            TouchControl t;
            t.slot = (int)c.getNum("i", -1);
            if (t.slot < 0 || t.slot >= TOUCH_SLOTS) continue;
            t.type = c.getStr("type", "fader");
            t.page = (int)c.getNum("page", 0);
            t.x = (int)c.getNum("x"); t.y = (int)c.getNum("y");
            t.w = std::max(1, (int)c.getNum("w", 1)); t.h = std::max(1, (int)c.getNum("h", 1));
            t.label = c.getStr("label");
            t.color = parseHexColor(c.getStr("color"));
            t.numHandles = t.type == "xy" ? 2 : 1;
            if (const Json* maps = c.get("maps")) {
                for (size_t s = 0; s < maps->arr.size() && s < 2; ++s) {
                    const int h = (int)maps->arr[s].getNum("h", -1);
                    t.handles[s] = (h >= 0 && h < TOUCH_HANDLES) ? h : -1; // Rack uses 2*slot+s
                    t.names[s] = maps->arr[s].getStr("name");
                }
            }
            out.controls.push_back(t);
        }
    }
    return true;
}

// ------------------------------------------------------------------------------------------
// TCP + WebSocket client

#ifdef _WIN32
typedef SOCKET rb_tcp_t;
static const rb_tcp_t RB_TCP_INVALID = INVALID_SOCKET;
inline void rbTcpClose(rb_tcp_t s) { closesocket(s); }
#else
typedef int rb_tcp_t;
static const rb_tcp_t RB_TCP_INVALID = -1;
inline void rbTcpClose(rb_tcp_t s) { ::close(s); }
#endif

class WsClient {
public:
    WsClient() {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    }
    ~WsClient() {
        close();
#ifdef _WIN32
        WSACleanup();
#endif
    }

    bool connected() const { return fd != RB_TCP_INVALID && upgraded; }

    // ip in host byte order. Blocks for at most timeoutMs.
    bool connect(uint32_t ip, uint16_t port, int timeoutMs = 1500) {
        close();
        fd = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (fd == RB_TCP_INVALID) return false;
        setNonBlocking(true);
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(port);
        a.sin_addr.s_addr = htonl(ip);
        ::connect(fd, (sockaddr*)&a, sizeof a);
        if (!waitWritable(timeoutMs) || socketError()) { close(); return false; }
        int one = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);

        char ipStr[32];
        std::snprintf(ipStr, sizeof ipStr, "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
        const std::string req = std::string("GET /ws HTTP/1.1\r\nHost: ") + ipStr + ":" + std::to_string(port) +
            "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: UmFja0JyaWRnZVNlbmQxMg==\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n";
        if (!sendAll(req.data(), req.size())) { close(); return false; }
        // Read the HTTP response headers
        std::string resp;
        const double deadline = touchNow() + timeoutMs / 1000.0;
        while (resp.find("\r\n\r\n") == std::string::npos) {
            const double left = deadline - touchNow();
            if (left <= 0 || !waitReadable((int)(left * 1000) + 1)) { close(); return false; }
            char b[1024];
            const int n = (int)::recv(fd, b, sizeof b, 0);
            if (n <= 0) { close(); return false; }
            resp.append(b, (size_t)n);
            if (resp.size() > 16384) { close(); return false; }
        }
        if (resp.compare(0, 12, "HTTP/1.1 101") != 0) { close(); return false; }
        rx = resp.substr(resp.find("\r\n\r\n") + 4); // any frame bytes that came along
        upgraded = true;
        return true;
    }

    void close() {
        if (fd != RB_TCP_INVALID) rbTcpClose(fd);
        fd = RB_TCP_INVALID;
        upgraded = false;
        rx.clear();
        frag.clear();
    }

    bool sendText(const std::string& s) { return sendFrame(0x1, s); }

    // Waits up to timeoutMs for data, then returns any complete text messages.
    // Returns false if the connection was lost.
    bool poll(int timeoutMs, std::vector<std::string>& messages) {
        if (!connected()) return false;
        if (rx.empty() && !waitReadable(timeoutMs)) return true;
        if (waitReadable(0)) {
            char b[65536];
            const int n = (int)::recv(fd, b, sizeof b, 0);
            if (n <= 0) {
                if (n < 0 && wouldBlock()) return true;
                close();
                return false;
            }
            rx.append(b, (size_t)n);
        }
        // Parse frames (the server doesn't mask)
        for (;;) {
            if (rx.size() < 2) break;
            const uint8_t b0 = (uint8_t)rx[0], b1 = (uint8_t)rx[1];
            uint64_t len = b1 & 0x7F;
            size_t hdr = 2;
            if (len == 126) { if (rx.size() < 4) break; len = ((uint8_t)rx[2] << 8) | (uint8_t)rx[3]; hdr = 4; }
            else if (len == 127) {
                if (rx.size() < 10) break;
                len = 0;
                for (int k = 0; k < 8; ++k) len = (len << 8) | (uint8_t)rx[2 + k];
                hdr = 10;
            }
            const bool masked = (b1 & 0x80) != 0;
            if (masked) hdr += 4;
            if (len > (64u << 20)) { close(); return false; }
            if (rx.size() < hdr + len) break;
            std::string payload = rx.substr(hdr, (size_t)len);
            if (masked) for (size_t k = 0; k < payload.size(); ++k) payload[k] ^= rx[hdr - 4 + (k & 3)];
            rx.erase(0, hdr + (size_t)len);
            const uint8_t op = b0 & 0x0F;
            const bool fin = (b0 & 0x80) != 0;
            if (op == 0x1 || op == 0x0) {
                frag += payload;
                if (fin) { messages.push_back(frag); frag.clear(); }
            }
            else if (op == 0x9) sendFrame(0xA, payload);
            else if (op == 0x8) { close(); return false; }
        }
        return true;
    }

private:
    bool sendFrame(uint8_t op, const std::string& payload) {
        if (!connected()) return false;
        std::string f;
        f += char(0x80 | op);
        const size_t n = payload.size();
        if (n < 126) f += char(0x80 | n);
        else if (n < 65536) { f += char(0x80 | 126); f += char(n >> 8); f += char(n & 0xFF); }
        else { f += char(0x80 | 127); for (int k = 7; k >= 0; --k) f += char((uint64_t(n) >> (8 * k)) & 0xFF); }
        const uint8_t mask[4] = {0x5a, 0x13, 0xc7, 0x2e};
        f.append((const char*)mask, 4);
        for (size_t k = 0; k < n; ++k) f += char(payload[k] ^ mask[k & 3]);
        if (!sendAll(f.data(), f.size())) { close(); return false; }
        return true;
    }
    bool sendAll(const char* p, size_t n) {
        while (n > 0) {
            if (!waitWritable(1000)) return false;
            const int k = (int)::send(fd, p, (int)n, 0);
            if (k <= 0) { if (k < 0 && wouldBlock()) continue; return false; }
            p += k; n -= (size_t)k;
        }
        return true;
    }
    void setNonBlocking(bool on) {
#ifdef _WIN32
        u_long m = on ? 1 : 0;
        ioctlsocket(fd, FIONBIO, &m);
#else
        const int fl = fcntl(fd, F_GETFL, 0);
        fcntl(fd, F_SETFL, on ? (fl | O_NONBLOCK) : (fl & ~O_NONBLOCK));
#endif
    }
    bool wait(int ms, bool write) {
        if (fd == RB_TCP_INVALID) return false;
        fd_set s;
        FD_ZERO(&s);
        FD_SET(fd, &s);
        timeval tv;
        tv.tv_sec = ms / 1000;
        tv.tv_usec = (ms % 1000) * 1000;
        const int r = ::select((int)fd + 1, write ? nullptr : &s, write ? &s : nullptr, nullptr, &tv);
        return r > 0;
    }
    bool waitReadable(int ms) { return wait(ms, false); }
    bool waitWritable(int ms) { return wait(ms, true); }
    bool socketError() {
        int err = 0;
        socklen_t len = sizeof err;
        getsockopt(fd, SOL_SOCKET, SO_ERROR, (char*)&err, &len);
        return err != 0;
    }
    static bool wouldBlock() {
#ifdef _WIN32
        return WSAGetLastError() == WSAEWOULDBLOCK;
#else
        return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
    }

    rb_tcp_t fd = RB_TCP_INVALID;
    bool upgraded = false;
    std::string rx, frag;
};

// ------------------------------------------------------------------------------------------
// TouchLink: keeps a connection to one Touch Panel and both sides of every handle in sync.
//
// Values from the plugin (host automation, or the plugin window) are sent only once Rack has
// reported that handle, and only when they differ from what Rack has: a new plugin on a track
// must not reset the patch's knobs to the plugin's defaults.
// Values from Rack (the Pi's touch screen, or someone turning the knob in Rack) are flagged
// for the plugin to pass to the host, except right after the plugin itself sent that handle,
// when they're only Rack echoing back what it was told.

class TouchLink {
public:
    TouchLink() {
        for (int h = 0; h < TOUCH_HANDLES; ++h) {
            rack[h] = 0.f; known[h] = false; remoteChanged[h] = false;
            pending[h] = -1.f; lastSent[h] = -100.0;
        }
        running = true;
        thread = std::thread([this] { loop(); });
    }
    ~TouchLink() {
        running = false;
        if (thread.joinable()) thread.join();
    }

    // Where to connect. port 0 or ip 0 = disconnect.
    void setTarget(uint32_t ip, uint16_t port) { target = (uint64_t(ip) << 16) | port; }

    bool isConnected() const { return connectedFlag.load(); }
    // The last try to connect to the current target failed (nothing on that port)
    bool connectFailed() const { return failedFlag.load(); }
    uint64_t layoutVersion() const { return layoutVer.load(); }

    // A value from the plugin side. Thread-safe; the network thread sends it.
    void set(int h, float v) {
        if (h < 0 || h >= TOUCH_HANDLES || !known[h].load()) return;
        // Same as Rack has: nothing to send, and any older value still waiting is out of date
        if (std::fabs(v - rack[h].load()) < 1e-5f) { pending[h] = -1.f; return; }
        pending[h] = std::min(1.f, std::max(0.f, v));
        anyPending = true;
    }

    // For the plugin's audio thread: handles whose value Rack changed. Clears the flag.
    bool takeRemoteChange(int h, float& v) {
        if (!remoteChanged[h].load()) return false;
        remoteChanged[h] = false;
        v = rack[h].load();
        return true;
    }
    bool isKnown(int h) const { return known[h].load(); }
    float value(int h) const { return rack[h].load(); }

    // For the window: a copy of the layout and the display texts.
    void snapshot(TouchLayout& l, std::vector<std::string>& texts) {
        std::lock_guard<std::mutex> lk(mtx);
        l = layout;
        texts = text;
    }

    // Echo window: values from Rack for a handle are ignored this long after the plugin sent it.
    double echoSeconds = 0.4;

private:
    void loop() {
        WsClient ws;
        uint64_t cur = 0;
        double nextTry = 0;
        double lastFlush = 0;
        std::vector<std::string> msgs;
        while (running) {
            const uint64_t want = target.load();
            const uint32_t ip = uint32_t(want >> 16);
            const uint16_t port = uint16_t(want & 0xFFFF);
            if (want != cur) {
                ws.close();
                disconnected();
                cur = want;
                nextTry = 0;
                failedFlag = false;
            }
            if (!ws.connected()) {
                if (connectedFlag) disconnected();
                if (!ip || !port || touchNow() < nextTry) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    continue;
                }
                if (!ws.connect(ip, port)) { failedFlag = true; nextTry = touchNow() + 2.0; continue; }
                failedFlag = false;
                connectedFlag = true;
            }
            msgs.clear();
            if (!ws.poll(8, msgs)) { disconnected(); nextTry = touchNow() + 1.0; continue; }
            for (auto& m : msgs) onMessage(m);

            // Send what the plugin changed, at most ~60 times a second
            const double now = touchNow();
            if (anyPending.load() && now - lastFlush >= 1.0 / 60.0) {
                lastFlush = now;
                anyPending = false;
                std::string out;
                char b[48];
                for (int h = 0; h < TOUCH_HANDLES; ++h) {
                    const float v = pending[h].exchange(-1.f);
                    if (v < 0) continue;
                    std::snprintf(b, sizeof b, "s %d %.5f", h, v);
                    if (!out.empty()) out += ';';
                    out += b;
                    rack[h] = v;
                    lastSent[h] = now;
                }
                if (!out.empty() && !ws.sendText(out)) { disconnected(); nextTry = touchNow() + 1.0; }
            }
        }
        ws.close();
    }

    void disconnected() {
        connectedFlag = false;
        for (int h = 0; h < TOUCH_HANDLES; ++h) { known[h] = false; pending[h] = -1.f; }
        std::lock_guard<std::mutex> lk(mtx);
        layout = TouchLayout();
        text.assign(TOUCH_HANDLES, std::string());
        ++layoutVer;
    }

    void onMessage(const std::string& m) {
        Json j;
        if (!Json::parse(m, j)) return;
        const std::string t = j.getStr("t");
        if (t == "layout") {
            TouchLayout l;
            if (!parseLayout(j, l)) return;
            std::lock_guard<std::mutex> lk(mtx);
            layout = l;
            ++layoutVer;
        }
        else if (t == "values") {
            const Json* v = j.get("v");
            if (!v) return;
            bool seen[TOUCH_HANDLES] = {};
            const double now = touchNow();
            std::lock_guard<std::mutex> lk(mtx);
            if (text.size() != (size_t)TOUCH_HANDLES) text.assign(TOUCH_HANDLES, std::string());
            for (auto& e : v->arr) {
                if (e.type != Json::ARR || e.arr.size() < 2) continue;
                const int h = (int)e.arr[0].num;
                if (h < 0 || h >= TOUCH_HANDLES) continue;
                const float val = (float)e.arr[1].num;
                seen[h] = true;
                if (e.arr.size() > 2) text[h] = e.arr[2].str;
                if (now - lastSent[h] < echoSeconds) continue; // Rack repeating what we sent
                if (!known[h] || std::fabs(val - rack[h].load()) > 1e-4f) {
                    rack[h] = val;
                    remoteChanged[h] = true;
                }
                known[h] = true;
            }
            for (int h = 0; h < TOUCH_HANDLES; ++h) if (!seen[h]) { known[h] = false; text[h].clear(); }
        }
    }

    std::thread thread;
    std::atomic<bool> running{false};
    std::atomic<uint64_t> target{0};
    std::atomic<bool> connectedFlag{false};
    std::atomic<bool> failedFlag{false};
    std::atomic<uint64_t> layoutVer{0};
    std::atomic<float> rack[TOUCH_HANDLES];
    std::atomic<bool> known[TOUCH_HANDLES];
    std::atomic<bool> remoteChanged[TOUCH_HANDLES];
    std::atomic<float> pending[TOUCH_HANDLES];
    double lastSent[TOUCH_HANDLES];          // network thread only
    std::atomic<bool> anyPending{false};
    std::mutex mtx;
    TouchLayout layout;
    std::vector<std::string> text = std::vector<std::string>(TOUCH_HANDLES);
};

// ------------------------------------------------------------------------------------------
// The Vessels that answered the plugin's QUERY

struct VesselInfo {
    std::string name;    // hostname
    uint32_t ip = 0;
    uint16_t touchPort = 0;
    bool saysTouchPort = true;  // false: a Receiver before 2.2, so touchPort is only a guess
    double lastSeen = 0;
};

class VesselList {
public:
    static constexpr double STALE = 6.0; // seconds without a HELLO before a Vessel drops off

    void seen(const std::string& name, uint32_t ip, uint16_t touchPort, bool saysTouchPort = true) {
        std::lock_guard<std::mutex> lk(mtx);
        const double now = touchNow();
        for (auto& v : list) {
            if (v.name == name && v.ip == ip) { v.touchPort = touchPort; v.saysTouchPort = saysTouchPort; v.lastSeen = now; return; }
        }
        VesselInfo v;
        v.name = name; v.ip = ip; v.touchPort = touchPort; v.saysTouchPort = saysTouchPort; v.lastSeen = now;
        list.push_back(v);
    }

    void clear() { std::lock_guard<std::mutex> lk(mtx); list.clear(); }

    std::vector<VesselInfo> current() {
        std::lock_guard<std::mutex> lk(mtx);
        const double now = touchNow();
        std::vector<VesselInfo> out;
        std::vector<VesselInfo> keep;
        for (auto& v : list) {
            if (now - v.lastSeen < 60.0) keep.push_back(v);
            if (now - v.lastSeen < STALE) out.push_back(v);
        }
        list.swap(keep);
        return out;
    }

    // Which Vessel to use. chosen = saved hostname ("" = none yet), chosenIp = its last address
    // (0 = unknown). Returns false if it isn't there. Several Vessels can share a hostname (they're
    // all "vessel" unless renamed), so the address decides between them; if the chosen one moved
    // to a new address, it's followed there and chosenIp is updated.
    // If nothing is chosen and exactly one Vessel answers, that one is used and becomes the choice.
    bool pick(std::string& chosen, uint32_t& chosenIp, VesselInfo& out) {
        const std::vector<VesselInfo> now = current();
        if (chosen.empty()) {
            if (now.size() != 1) return false;
            out = now[0];
            chosen = out.name;
            chosenIp = out.ip;
            return true;
        }
        const VesselInfo* best = nullptr;
        for (auto& v : now) {
            if (v.name != chosen) continue;
            if (v.ip == chosenIp) { best = &v; break; }
            if (!best || v.lastSeen > best->lastSeen) best = &v;
        }
        if (!best) return false;
        out = *best;
        chosenIp = out.ip;
        return true;
    }

private:
    std::mutex mtx;
    std::vector<VesselInfo> list;
};

} // namespace rackbridge

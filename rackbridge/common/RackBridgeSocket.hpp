// Minimal portable UDP socket wrapper (Windows / Linux / macOS).
#pragma once
#include <cstdint>
#include <cstring>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET rb_socket_t;
  #define RB_INVALID_SOCKET INVALID_SOCKET
#else
  #include <sys/socket.h>
  #include <sys/time.h>
  #include <netinet/in.h>
  #include <netinet/ip.h>
  #include <arpa/inet.h>
  #include <unistd.h>
  #include <fcntl.h>
  typedef int rb_socket_t;
  #define RB_INVALID_SOCKET (-1)
#endif

namespace rackbridge {

struct Endpoint {
    uint32_t ip = 0;    // host byte order
    uint16_t port = 0;  // host byte order
    bool valid() const { return ip != 0 && port != 0; }
    uint64_t pack() const { return (uint64_t(ip) << 16) | port; }
    static Endpoint unpack(uint64_t v) { Endpoint e; e.ip = uint32_t(v >> 16); e.port = uint16_t(v & 0xffff); return e; }
};

class UdpSocket {
public:
    UdpSocket() {
#ifdef _WIN32
        WSADATA wsa;
        WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    }
    ~UdpSocket() {
        close();
#ifdef _WIN32
        WSACleanup();
#endif
    }

    bool open() {
        close();
        fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd == RB_INVALID_SOCKET) return false;
        int yes = 1;
        ::setsockopt(fd, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof yes);
        // Low-latency DSCP (EF) so Wi-Fi WMM puts us in the voice queue where supported.
        int tos = 0xB8;
        ::setsockopt(fd, IPPROTO_IP, IP_TOS, (const char*)&tos, sizeof tos);
        return true;
    }

    bool bind(uint16_t port) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        a.sin_port = htons(port);
        return ::bind(fd, (sockaddr*)&a, sizeof a) == 0;
    }

    void setRecvTimeoutMs(int ms) {
#ifdef _WIN32
        DWORD t = ms;
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof t);
#else
        timeval tv{ms / 1000, (ms % 1000) * 1000};
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
    }

    int sendTo(const void* buf, size_t len, Endpoint to) {
        if (fd == RB_INVALID_SOCKET) return -1;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(to.ip);
        a.sin_port = htons(to.port);
        return (int)::sendto(fd, (const char*)buf, (int)len, 0, (sockaddr*)&a, sizeof a);
    }

    // Returns bytes received, or <= 0 on timeout/error.
    int recvFrom(void* buf, size_t len, Endpoint& from) {
        if (fd == RB_INVALID_SOCKET) return -1;
        sockaddr_in a{};
#ifdef _WIN32
        int alen = sizeof a;
#else
        socklen_t alen = sizeof a;
#endif
        int n = (int)::recvfrom(fd, (char*)buf, (int)len, 0, (sockaddr*)&a, &alen);
        if (n > 0) {
            from.ip = ntohl(a.sin_addr.s_addr);
            from.port = ntohs(a.sin_port);
        }
        return n;
    }

    void close() {
        if (fd == RB_INVALID_SOCKET) return;
#ifdef _WIN32
        ::closesocket(fd);
#else
        ::shutdown(fd, SHUT_RDWR);
        ::close(fd);
#endif
        fd = RB_INVALID_SOCKET;
    }

    bool isOpen() const { return fd != RB_INVALID_SOCKET; }

private:
    rb_socket_t fd = RB_INVALID_SOCKET;
};

} // namespace rackbridge

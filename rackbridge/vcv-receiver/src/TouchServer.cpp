#include "TouchServer.hpp"

#ifndef _WIN32
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace touch {

// ---------------------------------------------------------------- SHA-1 + base64 (for the WS handshake)

static void sha1(const uint8_t* data, size_t len, uint8_t out[20]) {
	uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
	std::vector<uint8_t> msg(data, data + len);
	const uint64_t bitLen = (uint64_t)len * 8;
	msg.push_back(0x80);
	while (msg.size() % 64 != 56) msg.push_back(0);
	for (int i = 7; i >= 0; --i) msg.push_back(uint8_t(bitLen >> (i * 8)));
	auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
	for (size_t off = 0; off < msg.size(); off += 64) {
		uint32_t w[80];
		for (int i = 0; i < 16; ++i)
			w[i] = (uint32_t)msg[off + 4 * i] << 24 | (uint32_t)msg[off + 4 * i + 1] << 16 | (uint32_t)msg[off + 4 * i + 2] << 8 | msg[off + 4 * i + 3];
		for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
		uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
		for (int i = 0; i < 80; ++i) {
			uint32_t f, k;
			if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
			else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
			else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
			else { f = b ^ c ^ d; k = 0xCA62C1D6; }
			const uint32_t t = rol(a, 5) + f + e + k + w[i];
			e = d; d = c; c = rol(b, 30); b = a; a = t;
		}
		h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
	}
	for (int i = 0; i < 5; ++i)
		for (int j = 0; j < 4; ++j) out[i * 4 + j] = uint8_t(h[i] >> (24 - 8 * j));
}

static std::string base64(const uint8_t* d, size_t n) {
	static const char* T = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string s;
	for (size_t i = 0; i < n; i += 3) {
		uint32_t v = d[i] << 16 | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
		s += T[(v >> 18) & 63];
		s += T[(v >> 12) & 63];
		s += i + 1 < n ? T[(v >> 6) & 63] : '=';
		s += i + 2 < n ? T[v & 63] : '=';
	}
	return s;
}

std::string TouchServer::websocketAccept(const std::string& key) {
	const std::string s = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
	uint8_t dig[20];
	sha1((const uint8_t*)s.data(), s.size(), dig);
	return base64(dig, 20);
}

// ---------------------------------------------------------------- public API

void TouchServer::start(uint16_t port, std::string html) {
	stop();
	port_ = port;
	html_ = std::move(html);
	running_ = true;
	thread_ = std::thread([this] { loop(); });
}

void TouchServer::stop() {
	running_ = false;
	if (thread_.joinable()) thread_.join();
}

void TouchServer::setLayout(const std::string& json) {
	std::lock_guard<std::mutex> lk(mtx_);
	if (json == layout_) return;
	layout_ = json;
	++layoutVer_;
}

void TouchServer::setValues(const std::string& json) {
	std::lock_guard<std::mutex> lk(mtx_);
	if (json == values_) return;
	values_ = json;
	++valuesVer_;
}

#ifdef _WIN32
void TouchServer::loop() { listenFailed = true; }
#else

// ---------------------------------------------------------------- server loop

namespace {

struct Client {
	int fd = -1;
	bool ws = false;
	std::string in;
	uint64_t layoutVer = 0, valuesVer = 0;
};

bool sendAll(int fd, const void* buf, size_t len) {
	const char* p = (const char*)buf;
	while (len > 0) {
		ssize_t n = ::send(fd, p, len, MSG_NOSIGNAL);
		if (n <= 0) return false;
		p += n;
		len -= (size_t)n;
	}
	return true;
}

bool sendFrame(int fd, uint8_t opcode, const std::string& payload) {
	std::string f;
	f += char(0x80 | opcode);
	const size_t n = payload.size();
	if (n < 126) f += char(n);
	else if (n < 65536) { f += char(126); f += char(n >> 8); f += char(n & 0xff); }
	else { f += char(127); for (int i = 7; i >= 0; --i) f += char((uint64_t)n >> (8 * i)); }
	f += payload;
	return sendAll(fd, f.data(), f.size());
}

std::string headerValue(const std::string& req, const char* name) {
	// case-insensitive header lookup
	std::string lower = req;
	for (char& c : lower) c = (char)tolower((unsigned char)c);
	std::string key = std::string("\r\n") + name + ":";
	for (char& c : key) c = (char)tolower((unsigned char)c);
	size_t p = lower.find(key);
	if (p == std::string::npos) return "";
	p += key.size();
	size_t e = req.find("\r\n", p);
	std::string v = req.substr(p, e - p);
	while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(v.begin());
	while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
	return v;
}

} // namespace

void TouchServer::loop() {
	int lfd = -1;
	std::vector<Client> clients;
	double nextBindTry = 0;
	auto now = [] {
		timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		return ts.tv_sec + ts.tv_nsec * 1e-9;
	};

	while (running_) {
		// (Re)open listening socket
		if (lfd < 0 && now() >= nextBindTry) {
			lfd = ::socket(AF_INET, SOCK_STREAM, 0);
			int yes = 1;
			setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
			sockaddr_in a{};
			a.sin_family = AF_INET;
			a.sin_addr.s_addr = htonl(INADDR_ANY);
			a.sin_port = htons(port_);
			if (::bind(lfd, (sockaddr*)&a, sizeof a) != 0 || ::listen(lfd, 8) != 0) {
				::close(lfd);
				lfd = -1;
				listenFailed = true;
				nextBindTry = now() + 2.0;
			}
			else {
				listenFailed = false;
			}
		}

		std::vector<pollfd> pfds;
		if (lfd >= 0) pfds.push_back({lfd, POLLIN, 0});
		for (auto& c : clients) pfds.push_back({c.fd, POLLIN, 0});
		if (pfds.empty()) { usleep(20000); continue; }
		::poll(pfds.data(), pfds.size(), 15);

		size_t pi = 0;
		if (lfd >= 0) {
			if (pfds[pi].revents & POLLIN) {
				int cfd = ::accept(lfd, nullptr, nullptr);
				if (cfd >= 0) {
					int one = 1;
					setsockopt(cfd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
					timeval tv{0, 200000};
					setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
					Client c;
					c.fd = cfd;
					clients.push_back(c);
				}
			}
			++pi;
		}

		// Read from clients (pfds after the listener map 1:1 to clients present before accept)
		const size_t nPolled = pfds.size() - pi;
		for (size_t k = 0; k < nPolled; ++k) {
			Client& c = clients[k];
			const short re = pfds[pi + k].revents;
			if (!(re & (POLLIN | POLLHUP | POLLERR))) continue;
			char buf[4096];
			ssize_t n = ::recv(c.fd, buf, sizeof buf, MSG_DONTWAIT);
			if (n <= 0) { ::close(c.fd); c.fd = -1; continue; }
			c.in.append(buf, (size_t)n);
			if (c.in.size() > (1 << 20)) { ::close(c.fd); c.fd = -1; continue; }

			if (!c.ws) {
				size_t end = c.in.find("\r\n\r\n");
				if (end == std::string::npos) continue;
				std::string req = c.in.substr(0, end + 2);
				c.in.erase(0, end + 4);
				std::string path;
				{
					size_t s1 = req.find(' '), s2 = req.find(' ', s1 + 1);
					if (s1 != std::string::npos && s2 != std::string::npos) path = req.substr(s1 + 1, s2 - s1 - 1);
				}
				const std::string key = headerValue(req, "Sec-WebSocket-Key");
				if (path == "/ws" && !key.empty()) {
					std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: "
						+ websocketAccept(key) + "\r\n\r\n";
					if (!sendAll(c.fd, resp.data(), resp.size())) { ::close(c.fd); c.fd = -1; continue; }
					c.ws = true;
					c.layoutVer = c.valuesVer = 0; // force initial push below
				}
				else {
					std::string body, status = "200 OK", type = "text/html; charset=utf-8";
					if (path == "/" || path.rfind("/?", 0) == 0 || path == "/index.html") body = html_;
					else { status = "404 Not Found"; type = "text/plain"; body = "not found"; }
					std::string resp = "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size())
						+ "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + body;
					sendAll(c.fd, resp.data(), resp.size());
					::close(c.fd);
					c.fd = -1;
					continue;
				}
			}

			// WebSocket frames
			while (c.fd >= 0 && c.in.size() >= 2) {
				const uint8_t* p = (const uint8_t*)c.in.data();
				const uint8_t opcode = p[0] & 0x0f;
				const bool masked = p[1] & 0x80;
				uint64_t len = p[1] & 0x7f;
				size_t hdr = 2;
				if (len == 126) { if (c.in.size() < 4) break; len = (p[2] << 8) | p[3]; hdr = 4; }
				else if (len == 127) {
					if (c.in.size() < 10) break;
					len = 0;
					for (int i = 0; i < 8; ++i) len = (len << 8) | p[2 + i];
					hdr = 10;
				}
				if (len > 65536) { ::close(c.fd); c.fd = -1; break; }
				const size_t maskOff = hdr;
				if (masked) hdr += 4;
				if (c.in.size() < hdr + len) break;
				std::string payload = c.in.substr(hdr, (size_t)len);
				if (masked)
					for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= c.in[maskOff + (i & 3)];
				c.in.erase(0, hdr + (size_t)len);

				if (opcode == 0x1) {
					int handle;
					float value;
					// One message may carry several commands separated by ';'
					size_t pos = 0;
					while (pos < payload.size()) {
						size_t semi = payload.find(';', pos);
						std::string cmd = payload.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
						if (std::sscanf(cmd.c_str(), "s %d %f", &handle, &value) == 2 && onSet) onSet(handle, value);
						if (semi == std::string::npos) break;
						pos = semi + 1;
					}
				}
				else if (opcode == 0x8) { sendFrame(c.fd, 0x8, ""); ::close(c.fd); c.fd = -1; }
				else if (opcode == 0x9) { sendFrame(c.fd, 0xA, payload); }
			}
		}

		// Push updates to WebSocket clients
		{
			std::string layout, values;
			uint64_t lv, vv;
			{
				std::lock_guard<std::mutex> lk(mtx_);
				lv = layoutVer_; vv = valuesVer_;
				bool need = false;
				for (auto& c : clients) if (c.fd >= 0 && c.ws && (c.layoutVer != lv || c.valuesVer != vv)) need = true;
				if (need) { layout = layout_; values = values_; }
			}
			for (auto& c : clients) {
				if (c.fd < 0 || !c.ws) continue;
				if (c.layoutVer != lv && !layout.empty()) {
					if (!sendFrame(c.fd, 0x1, layout)) { ::close(c.fd); c.fd = -1; continue; }
					c.layoutVer = lv;
					c.valuesVer = 0; // re-send values after a layout change
				}
				if (c.valuesVer != vv && !values.empty()) {
					if (!sendFrame(c.fd, 0x1, values)) { ::close(c.fd); c.fd = -1; continue; }
					c.valuesVer = vv;
				}
			}
		}

		// Drop closed clients
		std::vector<Client> alive;
		int wsCount = 0;
		for (auto& c : clients) if (c.fd >= 0) { alive.push_back(std::move(c)); if (alive.back().ws) ++wsCount; }
		clients.swap(alive);
		clientCount = wsCount;
	}

	for (auto& c : clients) if (c.fd >= 0) ::close(c.fd);
	if (lfd >= 0) ::close(lfd);
	clientCount = 0;
}
#endif

} // namespace touch

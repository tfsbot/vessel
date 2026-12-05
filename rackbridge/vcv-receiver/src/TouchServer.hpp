// Tiny dependency-free HTTP + WebSocket server for the Touch Panel module (POSIX only).
//   GET /    -> the touch page (HTML string supplied by the module)
//   GET /ws  -> WebSocket. Server pushes layout JSON and values JSON whenever they change.
//               Client sends text messages "s <handle> <normalizedValue>".
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace touch {

class TouchServer {
public:
	~TouchServer() { stop(); }

	void start(uint16_t port, std::string html);
	void stop();

	// Called from the UI thread whenever content changes.
	void setLayout(const std::string& json);
	void setValues(const std::string& json);

	// Called on the server thread for each "set" message from a touch client.
	std::function<void(int handle, float value)> onSet;

	std::atomic<bool> listenFailed{false};
	std::atomic<int> clientCount{0};
	uint16_t port() const { return port_; }

	// Exposed for tests
	static std::string websocketAccept(const std::string& key);

private:
	void loop();

	std::thread thread_;
	std::atomic<bool> running_{false};
	uint16_t port_ = 0;
	std::string html_;

	std::mutex mtx_;
	std::string layout_, values_;
	uint64_t layoutVer_ = 0, valuesVer_ = 0;
};

} // namespace touch

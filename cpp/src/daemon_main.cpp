#include "shm_ring_buffer.hpp"
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <iostream>
#include <thread>

namespace {
std::atomic<bool> g_running{true};
void on_signal(int) { g_running.store(false); }
} // namespace 

int main(int argc, char** argv) {
	const char* name = "/adv_shm_bridge";
	int interval_us = 1000;
	for (int i = 1; i < argc; ++i) {
		if (std::strcmp(argv[i], "--name") == 0 && i + 1 < argc) name = argv[++i];
		else if (std::strcmp(argv[i], "--interval-us") == 0 && i + 1 < argc) interval_us = std::atoi(argv[++i]);
	}

	std::signal(SIGTERM, on_signal);
	std::signal(SIGINT, on_signal);

	shm_bridge_unlink(name);
	ShmBridgeHandle* h = shm_bridge_create(name, SHM_RING_CAPACITY, SHM_PAYLOAD_MAX_BYTES);
	if (!h) {
		std::cerr << "Failed to create shm: " << name << "\n";
		return 1;
	}

	uint64_t counter = 0;
	while (g_running.load()) {
		++counter;
		char buf[64];
		int n = std::snprintf(buf, sizeof(buf), "TICK-%llu", static_cast<unsigned long long>(counter));
		auto now = std::chrono::steady_clock::now().time_since_epoch();
		uint64_t ts = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
		shm_bridge_write(h, reinterpret_cast<const uint8_t*>(buf), static_cast<uint32_t>(n), ts);
		std::this_thread::sleep_for(std::chrono::microseconds(interval_us));
	}

	shm_bridge_close(h);
	shm_bridge_unlink(name);
	return 0;
}

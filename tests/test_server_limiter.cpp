#include "ServerLimiter.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int main() {
    ServerConfig config;
    config.cpu_percent = 50;
    config.memory_mb = 128;
    config.nice_value = 5;
    config.enable_random_pause = true;
    config.seed = 42;

    const std::vector<std::string> command = {
        "python3", "-c",
        "import time; [print('tick', i, flush=True) or time.sleep(0.5) for i in range(20)]"};

    ServerLimiter limiter;
    pid_t pid = limiter.startServer(command, config);
    if (pid < 0) {
        std::cerr << "FAIL: could not start server\n";
        return 1;
    }

    std::this_thread::sleep_for(std::chrono::seconds(1));
    if (!limiter.isRunning()) {
        std::cerr << "FAIL: server exited early\n";
        return 1;
    }

    if (!limiter.applyNetworkProfile("slow-3g")) {
        std::cout << "note: slow-3g not applied (run as root to test tc netem)\n";
    }

    std::this_thread::sleep_for(std::chrono::seconds(4));
    limiter.resetNetwork();

    limiter.stopServer();
    if (limiter.isRunning()) {
        std::cerr << "FAIL: server still running after stopServer()\n";
        return 1;
    }

    std::cout << "PASS: server limiter test finished cleanly\n";
    return 0;
}

#include "ClientLimiter.hpp"

#include <iostream>

namespace {

bool testNormalRun() {
    std::cout << "== Check 1: normal run under 50% CPU / 128 MB\n";

    ClientConfig config;
    config.cpu_percent = 50;
    config.memory_mb = 128;

    ClientLimiter limiter;
    ClientResult result = limiter.runClient(
        {"python3", "-c", "import time; print('client ok', flush=True); time.sleep(0.5)"},
        config);

    bool ok = result.pid > 0 && result.exit_code == 0 && !result.killed_by_signal &&
              !result.timed_out;
    std::cout << (ok ? "   ok\n" : "   FAILED: expected exit_code 0, no signal\n");
    return ok;
}

bool testTimeout() {
    std::cout << "== Check 2: 'sleep 10' with a 2 s timeout\n";

    ClientConfig config;
    config.timeout_sec = 2;

    ClientLimiter limiter;
    ClientResult result = limiter.runClient({"sleep", "10"}, config);

    bool ok = result.pid > 0 && result.timed_out && !limiter.isRunning();
    std::cout << (ok ? "   ok\n" : "   FAILED: expected timed_out == true\n");
    return ok;
}

}  // namespace

int main() {
    bool passed = testNormalRun();
    passed = testTimeout() && passed;

    std::cout << (passed ? "PASS: client limiter test finished cleanly\n"
                         : "FAIL: client limiter test\n");
    return passed ? 0 : 1;
}

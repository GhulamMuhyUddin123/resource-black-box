#include "HostCheck.hpp"

#include <iostream>
#include <sstream>

namespace {

int failures = 0;

HostSample fake(long available_kb, long swap_free_kb, const std::string& cpu_line) {
    std::istringstream mem("MemTotal: 1000 kB\nMemAvailable: " +
                           std::to_string(available_kb) + " kB\n" +
                           "SwapTotal: 200000 kB\nSwapFree: " +
                           std::to_string(swap_free_kb) + " kB\n");
    std::istringstream stat(cpu_line);
    return parseHost(mem, stat);
}

void check(const char* name, bool got, bool want) {
    bool ok = got == want;
    if (!ok) failures++;
    std::cout << (ok ? "ok    " : "FAIL  ") << name << ": " << got << '\n';
}

}  // namespace

int main() {
    HostSample quiet = fake(600, 200000, "cpu 10 0 10 80 0 0 0 0\n");
    HostSample full_ram = fake(50, 200000, "cpu 10 0 10 80 0 0 0 0\n");
    HostSample swapping = fake(600, 100000, "cpu 10 0 10 80 0 0 0 0\n");
    HostSample busy_cpu = fake(600, 200000, "cpu 100 0 100 90 0 0 0 0\n");  // +180 busy of +190

    check("quiet", hostOverloaded(quiet, quiet, 0), false);
    check("full", hostOverloaded(quiet, full_ram, 0), true);
    check("swap grew 100 MB", hostOverloaded(quiet, swapping, 0), true);
    check("other processes busy", hostOverloaded(quiet, busy_cpu, 10), true);
    check("busy, but it was the target", hostOverloaded(quiet, busy_cpu, 90), false);

    std::cout << (failures == 0 ? "PASS: host check test\n" : "FAIL: host check test\n");
    return failures == 0 ? 0 : 1;
}

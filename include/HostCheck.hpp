#pragma once

#include <istream>

struct HostSample {
    double ram_percent = 0;
    long swap_used_kb = 0;
    unsigned long long cpu_busy = 0;
    unsigned long long cpu_total = 0;
};

HostSample parseHost(std::istream& meminfo, std::istream& stat);
HostSample readHost();  // real values, Linux only
bool hostOverloaded(const HostSample& first, const HostSample& last,
                    double target_cpu_percent);

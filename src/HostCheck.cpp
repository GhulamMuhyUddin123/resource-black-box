#include "HostCheck.hpp"

#include <fstream>
#include <string>

HostSample parseHost(std::istream& meminfo, std::istream& stat) {
    HostSample s;
    std::string key, unit;
    long value = 0, mem_total = 0, mem_free = 0, swap_total = 0, swap_free = 0;

    while (meminfo >> key >> value) {
        std::getline(meminfo, unit);  // skip the rest of the line
        if (key == "MemTotal:") mem_total = value;
        else if (key == "MemAvailable:") mem_free = value;
        else if (key == "SwapTotal:") swap_total = value;
        else if (key == "SwapFree:") swap_free = value;
    }
    if (mem_total > 0) s.ram_percent = 100.0 * (mem_total - mem_free) / mem_total;
    s.swap_used_kb = swap_total - swap_free;

    stat >> key;  // the "cpu" label
    unsigned long long v = 0;
    for (int i = 0; i < 8 && stat >> v; i++) {
        s.cpu_total += v;
        if (i != 3 && i != 4) s.cpu_busy += v;  // 3 = idle, 4 = iowait
    }
    return s;
}

HostSample readHost() {
    std::ifstream meminfo("/proc/meminfo");
    std::ifstream stat("/proc/stat");
    return parseHost(meminfo, stat);
}

bool hostOverloaded(const HostSample& first, const HostSample& last,
                    double target_cpu_percent) {
    if (last.ram_percent > 90) return true;
    if (last.swap_used_kb - first.swap_used_kb > 50 * 1024) return true;  // +50 MB
    if (last.cpu_total > first.cpu_total) {
        double busy = 100.0 * (last.cpu_busy - first.cpu_busy) /
                      (last.cpu_total - first.cpu_total);
        if (busy - target_cpu_percent > 50) return true;  // other processes
    }
    return false;
}

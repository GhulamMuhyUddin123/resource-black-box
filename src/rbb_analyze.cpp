// Usage: sudo ./rbb_analyze <cpu%> <mem_mb> <timeout_s> <command...>
#include "Analyzer.hpp"
#include "HostCheck.hpp"
#include "Report.hpp"
#include "ResourceRecorder.hpp"

#include <sys/resource.h>
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <vector>

struct Run {
    ClientResult result;
    bool host_pressure = false;
};

// CPU seconds used by all finished child processes so far.
double childCpuSeconds() {
    rusage u{};
    getrusage(RUSAGE_CHILDREN, &u);
    return u.ru_utime.tv_sec + u.ru_stime.tv_sec +
           (u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
}

Run runOnce(const std::vector<std::string>& cmd, const ClientConfig& config,
            const std::string& snapshot_file) {
    Run run;
    HostSample before = readHost();
    double cpu_before = childCpuSeconds();
    auto start = std::chrono::steady_clock::now();

    ClientLimiter limiter;                    // Huraira's module
    pid_t pid = limiter.startClient(cmd, config);
    if (pid < 0) return run;

    ResourceRecorder recorder(pid);           // Mujtaba's module
    recorder.start();
    run.result = limiter.waitForClient(config.timeout_sec);
    std::chrono::duration<double> wall = std::chrono::steady_clock::now() - start;
    recorder.stop();

    std::ofstream out(snapshot_file);
    out << "timestamp,cpu,ram_kb,swap_kb\n";
    for (const auto& s : recorder.getSnapshots())
        out << s.timestamp << ',' << s.cpuUsage << ',' << s.ramKB << ',' << s.swapKB << '\n';

    double target = 100.0 * (childCpuSeconds() - cpu_before) /
                    (wall.count() * sysconf(_SC_NPROCESSORS_ONLN));
    run.host_pressure = hostOverloaded(before, readHost(), target);
    return run;
}

int main(int argc, char** argv) {
    if (argc < 5 || geteuid() != 0) {
        std::cerr << "usage: sudo ./rbb_analyze <cpu%> <mem_mb> <timeout_s> <command...>\n";
        return 2;
    }
    ClientConfig limited;
    limited.cpu_percent = std::stoi(argv[1]);
    limited.memory_mb = std::stoi(argv[2]);
    limited.timeout_sec = std::stoi(argv[3]);
    std::vector<std::string> cmd(argv + 4, argv + argc);

    std::string name;
    for (const auto& a : cmd) name += (name.empty() ? "" : " ") + a;

    Run first = runOnce(cmd, limited, "snapshot.csv");
    if (first.result.pid < 0) return 2;

    Evidence e;
    e.result = first.result;
    e.host_pressure = first.host_pressure;

    if (hasFailed(first.result)) {
        ClientConfig baseline;                // no limits, same timeout
        baseline.timeout_sec = limited.timeout_sec;
        e.failed_baseline = hasFailed(runOnce(cmd, baseline, "snapshot_baseline.csv").result);
        e.failed_replay = hasFailed(runOnce(cmd, limited, "snapshot_replay.csv").result);
    }

    std::ofstream("report.json") << toJson(name, e);
    std::ofstream("report.xml") << toJUnit(name, e);
    std::string text = toText(name, e);
    std::ofstream("report.txt") << text;
    std::cout << "\n" << text;
}

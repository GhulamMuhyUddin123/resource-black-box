// Usage: sudo ./rbb_analyze <cpu%> <mem_mb> <timeout_s> <command...>
#include "Analyzer.hpp"
#include "HostCheck.hpp"
#include "Report.hpp"
#include "ResourceRecorder.hpp"

#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

struct Run {
    ClientResult result;
    bool host_pressure = false;
};

// Ctrl-C / SIGTERM: stop the current client so the normal path still reaps it,
// removes its cgroup and unlinks the recorder socket. A second signal uses SIGKILL.
volatile sig_atomic_t g_child = 0;
volatile sig_atomic_t g_interrupted = 0;

void onSignal(int) {
    int sig = g_interrupted ? SIGKILL : SIGTERM;
    g_interrupted = 1;
    if (g_child > 0) kill(g_child, sig);
}

void installSignalHandlers() {
    struct sigaction sa{};
    sa.sa_handler = onSignal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}

bool parseInt(const char* text, int min, int max, int& out) {
    try {
        size_t used = 0;
        out = std::stoi(text, &used);
        return text[used] == '\0' && out >= min && out <= max;
    } catch (const std::exception&) {
        return false;
    }
}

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
    g_child = pid;
    if (g_interrupted) kill(pid, SIGTERM);    // signal arrived during startClient

    ResourceRecorder recorder(pid);           // Mujtaba's module
    recorder.start();
    run.result = limiter.waitForClient(config.timeout_sec);
    g_child = 0;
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
    const char* usage =
        "usage: sudo ./rbb_analyze <cpu%> <mem_mb> <timeout_s> <command...>\n"
        "  cpu%       1-100 (100 = no CPU limit)\n"
        "  mem_mb     0 = no memory limit\n"
        "  timeout_s  0 = no timeout\n";
    if (argc < 5) {
        std::cerr << usage;
        return 2;
    }
    if (geteuid() != 0) {
        std::cerr << "rbb_analyze needs root for cgroups v2: run it with sudo\n";
        return 2;
    }
    ClientConfig limited;
    if (!parseInt(argv[1], 1, 100, limited.cpu_percent) ||
        !parseInt(argv[2], 0, 1 << 20, limited.memory_mb) ||
        !parseInt(argv[3], 0, 24 * 3600, limited.timeout_sec)) {
        std::cerr << "invalid number\n" << usage;
        return 2;
    }
    std::vector<std::string> cmd(argv + 4, argv + argc);
    installSignalHandlers();

    std::string name;
    for (const auto& a : cmd) name += (name.empty() ? "" : " ") + a;

    Run first = runOnce(cmd, limited, "snapshot.csv");
    if (first.result.pid < 0) return 2;

    Evidence e;
    e.result = first.result;
    e.host_pressure = first.host_pressure;

    if (hasFailed(first.result) && !g_interrupted) {
        ClientConfig baseline;                // no limits, same timeout
        baseline.timeout_sec = limited.timeout_sec;
        Run base = runOnce(cmd, baseline, "snapshot_baseline.csv");
        if (base.result.pid > 0 && !g_interrupted) e.failed_baseline = hasFailed(base.result);

        if (!g_interrupted) {
            Run replay = runOnce(cmd, limited, "snapshot_replay.csv");
            if (replay.result.pid > 0 && !g_interrupted) e.failed_replay = hasFailed(replay.result);
        }
    }

    if (g_interrupted) {
        std::cerr << "\ninterrupted: client stopped and cleaned up, no report written\n";
        return 130;
    }

    std::ofstream("report.json") << toJson(name, e);
    std::ofstream("report.xml") << toJUnit(name, e);
    std::string text = toText(name, e);
    std::ofstream("report.txt") << text;
    std::cout << "\n" << text;
}

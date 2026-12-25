#pragma once

#include <sys/types.h>

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct ServerConfig {
    int cpu_percent = 100;        // share of one CPU, 1-100 (100 = unlimited)
    int memory_mb = 0;            // 0 = unlimited
    int nice_value = 0;
    int cpu_core = -1;            // -1 = no pinning
    bool enable_random_pause = false;
    int seed = 42;
    std::string net_profile = "normal";
    std::string interface_name = "lo";
};

class ServerLimiter {
public:
    ServerLimiter() = default;
    ~ServerLimiter();

    ServerLimiter(const ServerLimiter&) = delete;
    ServerLimiter& operator=(const ServerLimiter&) = delete;

    pid_t startServer(const std::vector<std::string>& command, const ServerConfig& config);
    bool applyNetworkProfile(const std::string& profile, const std::string& iface = "lo");
    void resetNetwork(const std::string& iface = "lo");
    void stopServer();
    bool isRunning() const;

private:
    bool setupCgroup(pid_t pid, const ServerConfig& config);
    void removeCgroup();
    void pauseLoop(int seed);
    void stopPauseThread();

    pid_t pid_ = -1;
    std::string cgroup_path_;
    std::string active_iface_;   // interface with a netem qdisc we installed

    std::thread pause_thread_;
    std::mutex pause_mutex_;
    std::condition_variable pause_cv_;
    bool pausing_ = false;
};

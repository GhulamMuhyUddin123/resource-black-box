#pragma once

#include <sys/types.h>

#include <string>
#include <vector>

struct ClientConfig {
    int cpu_percent = 100;        // share of one CPU, 1-100 (100 = unlimited)
    int memory_mb = 0;            // 0 = unlimited
    int timeout_sec = 0;          // 0 = wait forever
    int nice_value = 0;
};

struct ClientResult {
    pid_t pid = -1;
    int exit_code = -1;           // valid only if the client exited normally
    int term_signal = 0;          // valid only if killed_by_signal
    bool timed_out = false;
    bool killed_by_signal = false;
};

class ClientLimiter {
public:
    ClientLimiter() = default;
    ~ClientLimiter();

    ClientLimiter(const ClientLimiter&) = delete;
    ClientLimiter& operator=(const ClientLimiter&) = delete;

    ClientResult runClient(const std::vector<std::string>& command, const ClientConfig& config);
    pid_t startClient(const std::vector<std::string>& command, const ClientConfig& config);
    ClientResult waitForClient(int timeout_sec = 0);
    void stopClient();
    bool isRunning() const;

private:
    bool setupCgroup(pid_t pid, const ClientConfig& config);
    void removeCgroup();

    pid_t pid_ = -1;
    std::string cgroup_path_;
};

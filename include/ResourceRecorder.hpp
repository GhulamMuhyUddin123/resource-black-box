#pragma once

#include <string>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <sys/types.h>

struct ResourceSample {
    long long timestamp = 0;
    double cpuUsage = 0;
    long ramKB = 0;
    long swapKB = 0;
    long long rxBytes = 0;          // whole host (all interfaces), not per process
    long long txBytes = 0;
};

class ResourceRecorder {
private:
    pid_t pid;
    unsigned long long previousCpu = 0;
    unsigned long long previousTotal = 0;
    std::deque<ResourceSample> buffer;
    std::mutex bufferMutex;
    std::thread worker;
    std::thread socketWorker;
    int serverFd = -1;
    std::string socketPath;
    std::atomic<bool> running{false};

public:
    explicit ResourceRecorder(pid_t targetPid);
    ~ResourceRecorder();

    ResourceSample sample();
    void start();
    void stop();
    void sendSnapshot(int clientFd);

    std::deque<ResourceSample> getSnapshots();
};

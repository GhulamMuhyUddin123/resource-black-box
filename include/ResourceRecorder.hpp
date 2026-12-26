#pragma once

#include <string>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <sys/types.h>

struct ResourceSample {
    long long timestamp;
    double cpuUsage;
    long ramKB;
    long swapKB;
    long long rxBytes;
    long long txBytes;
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

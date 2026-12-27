#include "ResourceRecorder.hpp"
#include <fstream>
#include <sstream>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <poll.h>

using namespace std;

ResourceRecorder::ResourceRecorder(pid_t targetPid)
    : pid(targetPid) {}

ResourceRecorder::~ResourceRecorder() {
    stop();
}

ResourceSample ResourceRecorder::sample() {
    ResourceSample data{};
    data.timestamp = time(nullptr);

    string base = "/proc/" + to_string(pid);

    ifstream statFile(base + "/stat");
    string line;
    getline(statFile, line);

    size_t end = line.rfind(')');

    if (end != string::npos && end + 2 <= line.size()) {
        istringstream ss(line.substr(end + 2));
        string field;
        unsigned long long utime = 0, stime = 0;

        for (int i = 3; i <= 15; i++) {
            ss >> field;

            // strtoull, not stoull: a half-read line from an exiting process must not
            // throw inside the sampling thread (that would call std::terminate).
            if (i == 14) utime = strtoull(field.c_str(), nullptr, 10);
            if (i == 15) stime = strtoull(field.c_str(), nullptr, 10);
        }

        ifstream cpuFile("/proc/stat");
        getline(cpuFile, line);

        istringstream cpuStream(line);
        cpuStream >> field;

        unsigned long long value, total = 0;

        while (cpuStream >> value)
            total += value;

        unsigned long long currentCpu = utime + stime;

        if (previousTotal != 0 &&
            total > previousTotal &&
            currentCpu >= previousCpu) {
            data.cpuUsage =
                100.0 * (currentCpu - previousCpu)
                / (total - previousTotal);
        }

        previousCpu = currentCpu;
        previousTotal = total;
    }

    ifstream statusFile(base + "/status");
    string key;

    while (statusFile >> key) {
        if (key == "VmRSS:")
            statusFile >> data.ramKB;
        else if (key == "VmSwap:")
            statusFile >> data.swapKB;

        statusFile.ignore(1000, '\n');
    }

    ifstream netFile("/proc/net/dev");

    getline(netFile, line);
    getline(netFile, line);

    while (getline(netFile, line)) {
        size_t colon = line.find(':');

        if (colon == string::npos)
            continue;

        istringstream netStream(line.substr(colon + 1));

        long long rx = 0, tx = 0, ignored = 0;

        netStream >> rx;

        for (int i = 0; i < 7; i++)
            netStream >> ignored;

        netStream >> tx;

        data.rxBytes += rx;
        data.txBytes += tx;
    }

    return data;
}

void ResourceRecorder::start() {
    if (running.exchange(true))
        return;

    socketPath = "/tmp/rbb-" + to_string(pid) + ".sock";

    serverFd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (serverFd < 0) {
        running = false;
        return;
    }

    sockaddr_un address{};
    address.sun_family = AF_UNIX;

    snprintf(address.sun_path, sizeof(address.sun_path),
             "%s", socketPath.c_str());

    unlink(socketPath.c_str());

    if (bind(serverFd, (sockaddr*)&address, sizeof(address)) < 0 ||
        listen(serverFd, 5) < 0) {
        close(serverFd);
        serverFd = -1;
        running = false;
        return;
    }

    socketWorker = thread([this]() {
        while (running) {
            pollfd pfd{serverFd, POLLIN, 0};

            if (poll(&pfd, 1, 200) <= 0)
                continue;

            int client = accept(serverFd, nullptr, nullptr);

            if (client < 0)
                continue;

            timeval timeout{1, 0};

            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
                       &timeout, sizeof(timeout));

            char command[32]{};
            ssize_t n = recv(client, command, sizeof(command), 0);

            if (n >= 4 && string(command, 4) == "mark")
                sendSnapshot(client);

            close(client);
        }
    });

    worker = thread([this]() {
        while (running) {
            ResourceSample data = sample();

            {
                lock_guard<mutex> lock(bufferMutex);

                buffer.push_back(data);

                if (buffer.size() > 60)
                    buffer.pop_front();
            }

            this_thread::sleep_for(chrono::seconds(1));
        }
    });
}

void ResourceRecorder::stop() {
    running = false;

    if (worker.joinable())
        worker.join();

    if (socketWorker.joinable())
        socketWorker.join();

    if (serverFd >= 0) {
        close(serverFd);
        serverFd = -1;
    }

    if (!socketPath.empty())
        unlink(socketPath.c_str());
}

deque<ResourceSample> ResourceRecorder::getSnapshots() {
    lock_guard<mutex> lock(bufferMutex);
    return buffer;
}

void ResourceRecorder::sendSnapshot(int clientFd) {
    auto snapshots = getSnapshots();
    string message = "[";

    for (size_t i = 0; i < snapshots.size(); i++) {
        const auto& s = snapshots[i];

        message += "{\"timestamp\":" + to_string(s.timestamp);
        message += ",\"cpu\":" + to_string(s.cpuUsage);
        message += ",\"ramKB\":" + to_string(s.ramKB);
        message += ",\"swapKB\":" + to_string(s.swapKB);
        message += ",\"rxBytes\":" + to_string(s.rxBytes);
        message += ",\"txBytes\":" + to_string(s.txBytes);
        message += "}";

        if (i + 1 < snapshots.size())
            message += ",";
    }

    message += "]\n";

    size_t sent = 0;

    while (sent < message.size()) {
        ssize_t n = send(
            clientFd,
            message.data() + sent,
            message.size() - sent,
            MSG_NOSIGNAL
        );

        if (n <= 0)
            break;

        sent += n;
    }
}

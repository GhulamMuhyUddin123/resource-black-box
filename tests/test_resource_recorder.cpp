#include "ResourceRecorder.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <unistd.h>

using namespace std;

int main() {
    ResourceRecorder recorder(getpid());

    cout << "Starting Resource Recorder..." << '\n';

    recorder.start();

    this_thread::sleep_for(chrono::seconds(5));

    recorder.stop();

    auto samples = recorder.getSnapshots();

    cout << "Total samples: " << samples.size() << '\n';

    for (const auto& s : samples) {
        cout << "Timestamp: " << s.timestamp << '\n';
        cout << "CPU: " << s.cpuUsage << "%" << '\n';
        cout << "RAM: " << s.ramKB << " KB" << '\n';
        cout << "Swap: " << s.swapKB << " KB" << '\n';
        cout << "RX: " << s.rxBytes << " bytes" << '\n';
        cout << "TX: " << s.txBytes << " bytes" << '\n';
        cout << "------------------------" << '\n';
    }

    if (!samples.empty())
        cout << "TEST PASSED" << '\n';
    else
        cout << "TEST FAILED" << '\n';

    return samples.empty() ? 1 : 0;
}

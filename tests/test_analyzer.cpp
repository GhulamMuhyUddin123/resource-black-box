#include "Analyzer.hpp"

#include <iostream>

int main() {
    Evidence e;
    e.result.killed_by_signal = true;
    e.result.term_signal = 11;  // SIGSEGV
    e.failed_baseline = true;
    std::cout << toString(classify(e)) << '\n';

    e.failed_baseline = false;
    e.failed_replay = true;
    std::cout << toString(classify(e)) << '\n';

    e.host_pressure = true;
    std::cout << toString(classify(e)) << '\n';
}

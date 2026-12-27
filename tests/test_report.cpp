#include "Report.hpp"

#include <fstream>
#include <iostream>

int main() {
    Evidence e;
    e.result.killed_by_signal = true;
    e.result.term_signal = 11;
    e.failed_baseline = true;

    std::ofstream("report.json") << toJson("checkout button froze", e);
    std::ofstream("report.xml") << toJUnit("checkout button froze", e);
    std::string text = toText("checkout button froze", e);
    std::ofstream("report.txt") << text;
    std::cout << text;
}

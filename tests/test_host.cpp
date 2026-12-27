#include "HostCheck.hpp"

#include <iostream>
#include <sstream>

HostSample fake(long available_kb) {
    std::istringstream mem("MemTotal: 1000 kB\nMemAvailable: " +
                           std::to_string(available_kb) + " kB\n");
    std::istringstream stat("cpu 10 0 10 80 0 0 0 0\n");
    return parseHost(mem, stat);
}

int main() {
    HostSample quiet = fake(600), full = fake(50);
    std::cout << "quiet: " << hostOverloaded(quiet, quiet, 0) << '\n';
    std::cout << "full:  " << hostOverloaded(quiet, full, 0) << '\n';
}

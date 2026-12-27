#include "Analyzer.hpp"

bool hasFailed(const ClientResult& r) {
    return r.timed_out || r.killed_by_signal || r.exit_code != 0;
}

Verdict classify(const Evidence& e) {
    if (!hasFailed(e.result)) return Verdict::Pass;
    if (e.failed_baseline == true) return Verdict::ApplicationBug;
    if (e.host_pressure) return Verdict::EnvironmentNoise;
    if (e.failed_baseline == false && e.failed_replay == true) return Verdict::LowResourceBug;
    return Verdict::Inconclusive;
}

std::string toString(Verdict v) {
    switch (v) {
        case Verdict::Pass: return "Pass";
        case Verdict::EnvironmentNoise: return "Environment Noise";
        case Verdict::LowResourceBug: return "Reproducible Low-Resource Bug";
        case Verdict::ApplicationBug: return "General Application Bug";
        case Verdict::Inconclusive: return "Inconclusive";
    }
    return "Inconclusive";
}

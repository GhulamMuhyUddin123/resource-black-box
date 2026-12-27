#include "Analyzer.hpp"

#include <iostream>

namespace {

int failures = 0;

void expect(const char* name, const Evidence& e, Verdict want) {
    Verdict got = classify(e);
    bool ok = got == want;
    if (!ok) failures++;
    std::cout << (ok ? "ok    " : "FAIL  ") << name << ": " << toString(got) << '\n';
}

}  // namespace

int main() {
    Evidence pass;
    pass.result.exit_code = 0;
    expect("clean exit", pass, Verdict::Pass);

    Evidence e;
    e.result.killed_by_signal = true;
    e.result.term_signal = 11;  // SIGSEGV
    expect("no baseline or replay yet", e, Verdict::Inconclusive);

    e.failed_baseline = true;
    expect("fails without limits", e, Verdict::ApplicationBug);

    e.failed_baseline = false;
    e.failed_replay = true;
    expect("passes without limits, fails on replay", e, Verdict::LowResourceBug);

    e.host_pressure = true;
    expect("reproduced on replay despite host pressure", e, Verdict::LowResourceBug);

    e.failed_replay = false;
    expect("host pressure, not reproduced", e, Verdict::EnvironmentNoise);

    e.host_pressure = false;
    expect("flaky, no pressure seen", e, Verdict::Inconclusive);

    std::cout << (failures == 0 ? "PASS: analyzer test\n" : "FAIL: analyzer test\n");
    return failures == 0 ? 0 : 1;
}

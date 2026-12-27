#pragma once

#include "ClientLimiter.hpp"

#include <optional>
#include <string>

enum class Verdict { Pass, EnvironmentNoise, LowResourceBug, ApplicationBug, Inconclusive };

struct Evidence {
    ClientResult result;                  // the run that is being judged
    bool host_pressure = false;           // was the whole machine overloaded?
    std::optional<bool> failed_baseline;  // failed without limits? (empty = not tried)
    std::optional<bool> failed_replay;    // failed again with same limits and seed?
};

bool hasFailed(const ClientResult& r);
Verdict classify(const Evidence& e);
std::string toString(Verdict v);

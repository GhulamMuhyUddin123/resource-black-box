#include "Report.hpp"

#include <sstream>

namespace {

std::string escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 32) out += ' ';
        else out += c;
    }
    return out;
}

std::string tri(const std::optional<bool>& v) {
    if (!v) return "null";
    return *v ? "true" : "false";
}

}  // namespace

std::string toJson(const std::string& test_name, const Evidence& e) {
    std::ostringstream o;
    o << std::boolalpha
      << "{\n"
      << "  \"test\": \"" << escape(test_name) << "\",\n"
      << "  \"verdict\": \"" << toString(classify(e)) << "\",\n"
      << "  \"exit_code\": " << e.result.exit_code << ",\n"
      << "  \"signal\": " << e.result.term_signal << ",\n"
      << "  \"timed_out\": " << e.result.timed_out << ",\n"
      << "  \"host_pressure\": " << e.host_pressure << ",\n"
      << "  \"failed_baseline\": " << tri(e.failed_baseline) << ",\n"
      << "  \"failed_replay\": " << tri(e.failed_replay) << "\n"
      << "}\n";
    return o.str();
}

namespace {

std::string xmlEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (static_cast<unsigned char>(c) < 32) out += ' ';
        else out += c;
    }
    return out;
}

}  // namespace

std::string toJUnit(const std::string& test_name, const Evidence& e) {
    Verdict v = classify(e);
    bool skipped = v == Verdict::EnvironmentNoise;
    bool failed = v != Verdict::Pass && !skipped;

    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<testsuite name=\"rbb\" tests=\"1\" failures=\"" << (failed ? 1 : 0)
      << "\" skipped=\"" << (skipped ? 1 : 0) << "\">\n"
      << "  <testcase name=\"" << xmlEscape(test_name) << "\">\n";
    if (failed) o << "    <failure message=\"" << toString(v) << "\"/>\n";
    if (skipped) o << "    <skipped message=\"" << toString(v) << "\"/>\n";
    o << "  </testcase>\n"
      << "</testsuite>\n";
    return o.str();
}

std::string toText(const std::string& test_name, const Evidence& e) {
    Verdict v = classify(e);

    std::string what = "passed";
    if (e.result.timed_out) what = "hung and was stopped by the timeout";
    else if (e.result.killed_by_signal)
        what = "was killed by signal " + std::to_string(e.result.term_signal);
    else if (e.result.exit_code != 0)
        what = "exited with code " + std::to_string(e.result.exit_code);

    std::string why = "No failure was detected.";
    if (v == Verdict::ApplicationBug)
        why = "It also fails without resource limits.";
    else if (v == Verdict::EnvironmentNoise)
        why = "The whole machine was overloaded at the time.";
    else if (v == Verdict::LowResourceBug)
        why = "It passes without limits and fails again when replayed with them.";
    else if (v == Verdict::Inconclusive)
        why = "Not enough evidence. Run a baseline and a replay.";

    return "Test:    " + test_name + "\n" +
           "Result:  " + what + "\n" +
           "Verdict: " + toString(v) + "\n" +
           "Reason:  " + why + "\n";
}

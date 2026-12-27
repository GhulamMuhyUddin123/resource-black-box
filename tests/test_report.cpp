#include "Report.hpp"

#include <fstream>
#include <iostream>

namespace {

int failures = 0;

void check(const char* name, bool ok) {
    if (!ok) failures++;
    std::cout << (ok ? "ok    " : "FAIL  ") << name << '\n';
}

bool contains(const std::string& s, const std::string& part) {
    return s.find(part) != std::string::npos;
}

}  // namespace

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

    check("text shows signal", contains(text, "was killed by signal 11"));
    check("text shows verdict", contains(text, "General Application Bug"));

    // Command lines can contain quotes, backslashes, <, & and newlines.
    const std::string name = "sh -c \"a<b && echo \\\\\"\nnext";
    std::string json = toJson(name, e);
    std::string xml = toJUnit(name, e);

    check("json escapes quotes and backslashes",
          contains(json, "\"test\": \"sh -c \\\"a<b && echo \\\\\\\\\\\" next\""));
    check("json has no raw newline in a string", !contains(json, "\nnext"));
    check("json leaves baseline as true", contains(json, "\"failed_baseline\": true"));
    check("json leaves untried replay as null", contains(json, "\"failed_replay\": null"));
    check("xml escapes < & and quotes",
          contains(xml, "name=\"sh -c &quot;a&lt;b &amp;&amp; echo"));
    check("xml marks the failure", contains(xml, "failures=\"1\""));

    std::cout << (failures == 0 ? "PASS: report test\n" : "FAIL: report test\n");
    return failures == 0 ? 0 : 1;
}

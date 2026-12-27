# resource-black-box

**OS-A-05: Operating Systems Lab, Fall 2026, BNU (Section A)**

Resource Black Box runs a client and a server under controlled low-resource conditions: CPU and memory caps, scheduler pauses and network throttling. It records `/proc` data around each failure and decides whether the failure is a real **Bug** or just environment **Noise**.

## Team

| Member | Roll No. | Module |
|---|---|---|
| Huraira Adnan | F2024-0936 | Client-Side Limiter & CLI Controller |
| Ghulam Muhy Uddin | F2024-1004 | Server-Side Limiter & Network Control |
| Muhammad Mujtaba Alam | F2024-0795 | Resource Recorder |
| Umair Javed | F2024-1035 | Analyzer, Reports & Optional Viewer |

## Repository Structure

```
resource-black-box/
├── CMakeLists.txt
├── include/
│   ├── ServerLimiter.hpp
│   ├── ClientLimiter.hpp
│   ├── ResourceRecorder.hpp
│   ├── Analyzer.hpp
│   ├── HostCheck.hpp
│   └── Report.hpp
├── src/
│   ├── ServerLimiter.cpp
│   ├── ClientLimiter.cpp
│   ├── ResourceRecorder.cpp
│   ├── Analyzer.cpp
│   ├── HostCheck.cpp
│   ├── Report.cpp
│   └── rbb_analyze.cpp          # end-to-end CLI: run, replay, verdict, reports
├── tests/
│   ├── test_server_limiter.cpp
│   ├── test_client_limiter.cpp
│   ├── test_resource_recorder.cpp
│   ├── test_analyzer.cpp
│   ├── test_report.cpp
│   ├── test_host.cpp
│   ├── test_plan.md
│   └── evidence/                # screenshots of verified runs
│       ├── test_server_limiter_pass.png
│       ├── test_server_limiter_pass_2.png
│       ├── test_client_limiter_pass.png
│       ├── test_resource_recorder_pass.png
│       ├── test_resource_recorder_pass2.png
│       ├── test_analyzer_pass.png
│       └── test_analyzer_integration.png
├── viewer/
│   └── viewer.html              # optional report viewer
└── docs/
    ├── 01-requirements/SRS.md
    └── 02-design-architecture/architecture.md
```

## Build and Run

Requirements: Linux with cgroups v2 (Ubuntu 22.04+), CMake 3.10+, a C++17 compiler, `iproute2` (`tc`), and `python3` for the test.

```bash
cmake -B build && cmake --build build && sudo ./build/test_server_limiter
sudo ./build/test_client_limiter
sudo ./build/test_resource_recorder

# Analyzer & Reports (no root needed; also runs with: cd build && ctest --output-on-failure)
./build/test_analyzer
./build/test_report
./build/test_host
sudo ./build/rbb_analyze <cpu%> <mem_mb> <timeout_s> <command...>
```

Without `sudo`, the limiter tests still run, but they skip the cgroup and `tc netem` steps and print warnings. `rbb_analyze` needs root. It runs the command under the given limits; if the command fails, it runs it again without limits and once more as a replay. It then writes `report.json`, `report.xml` (JUnit) and `report.txt` to the current directory. Ctrl-C stops the client and cleans up its cgroup; in that case no report is written.

To inspect a report, open `viewer/viewer.html` in a browser and choose the generated `report.json`.

If a run is killed hard (for example with `kill -9`), it can leave state behind. To clean up by hand:

```bash
sudo tc qdisc del dev lo root                                         # leftover netem rule
for d in /sys/fs/cgroup/rbb_*; do [ -d "$d" ] && sudo rmdir "$d"; done   # leftover cgroups
```

## Progress

All four core modules are implemented and verified on Ubuntu. The parts of the SRS that are still missing are listed under [Known gaps](#known-gaps).

- [x] **Server-Side Limiter & Network Control**: Ghulam Muhy Uddin, `feature/server-limiter`. cgroups v2 limits, seeded `SIGSTOP`/`SIGCONT` pauses, `tc netem` profiles and clean shutdown. TC-01 to TC-04 pass.
- [x] **Client-Side Limiter**: Huraira Adnan, `feature/client-limiter`. Pipe-synced cgroups v2 limits, `setpriority`, timeout enforcement with `SIGTERM`/`SIGKILL`, and exit-status decoding. TC-05 and TC-06 pass.
- [x] **Resource Recorder**: Muhammad Mujtaba Alam, `feature/resource-recorder`. Live `/proc` sampling of CPU %, RAM, swap and RX/TX bytes at 1 s intervals. TC-07 passes.
- [x] **Analyzer, Reports & Optional Viewer**: Umair Javed, `feature/analyzer`. Verdict classification, host overload check, text, JSON and JUnit XML reports, the `rbb_analyze` CLI and `viewer.html`. TC-11, the end-to-end integration run, passes. TC-08 to TC-10 need a fresh run after the audit fixes.

### Known gaps

These parts of the SRS are not built yet:

- **CLI Controller (FR-1, FR-6):** there is no `rbb` command with `run`/`mark`/`replay` subcommands. `rbb_analyze` covers the client side only, and its replay is an immediate re-run, not a run loaded from a saved configuration.
- **ServerLimiter integration (FR-2):** the server limiter and its `tc netem` profiles work and are tested, but `rbb_analyze` does not start a server or apply a network profile.
- **`rbb mark` (FR-3):** the recorder answers `mark` on its Unix socket, but there is no client program that sends it.
- **Recorder scope:** the recorder samples only the client's own PID, not its child processes. RX/TX bytes are totals for the whole host.

## Test Plan and Evidence

The full test plan with expected and observed results for TC-01 to TC-14 is in [tests/test_plan.md](tests/test_plan.md). Screenshots of the Ubuntu runs are in [tests/evidence/](tests/evidence/). After the audit fixes, TC-08 to TC-10 need a fresh run, and TC-12 to TC-14 are new and not yet run.

## Documentation

- [Software Requirements Specification](docs/01-requirements/SRS.md)
- [Architecture](docs/02-design-architecture/architecture.md)

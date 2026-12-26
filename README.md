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
├── include/                     # public headers (ServerLimiter.hpp, ClientLimiter.hpp, ...)
├── src/                         # module implementations
├── tests/
│   ├── test_server_limiter.cpp
│   ├── test_client_limiter.cpp
│   ├── test_resource_recorder.cpp
│   ├── test_plan.md
│   └── evidence/                # screenshots of verified runs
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
```

Without `sudo`, the test still runs, but it skips the cgroup and `tc netem` steps and prints warnings.

## Progress

- [x] **Server-Side Limiter & Network Control** (`feature/server-limiter`): cgroups v2 limits, seeded `SIGSTOP`/`SIGCONT` pauses, `tc netem` profiles and clean shutdown. Verified on Ubuntu; all four test cases pass (see [tests/test_plan.md](tests/test_plan.md)).
- [x] **Client-Side Limiter** (`feature/client-limiter`): pipe-synced cgroups v2 limits, `setpriority`, timeout enforcement with `SIGTERM`/`SIGKILL`, and exit-status decoding. Verified on Ubuntu; TC-05 and TC-06 pass.
- [ ] CLI Controller
- [x] **Resource Recorder** (`feature/resource-recorder`): live `/proc` sampling of CPU %, RAM, swap and RX/TX bytes at 1 s intervals. Verified on Ubuntu; TC-07 passes.
- [ ] Analyzer & Reports

## Documentation

- [Software Requirements Specification](docs/01-requirements/SRS.md)
- [Architecture](docs/02-design-architecture/architecture.md)

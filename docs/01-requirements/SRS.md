# Software Requirements Specification — Resource Black Box

**Project ID:** OS-A-05
**Course:** Operating Systems Lab, Fall 2026, BNU (Section A)

## 1. Overview

Flaky tests are hard to act on: a failure might be a real bug, or it might be the machine being slow at that moment. Resource Black Box runs a client and a server under controlled, low-resource conditions, records what the system was doing around each failure, and gives a verdict: **Bug** or **Noise**.

The tool has two goals:

1. **Controlled low-resource testing:** run target programs with limited CPU, memory and network bandwidth, and with scheduler pauses, so that faults show up on demand.
2. **Bug vs. Noise verdict:** use the recorded resource data and the exit status to decide whether a failure is environment noise or a real defect.

## 2. Team and Module Ownership

| Member | Roll No. | Module | Key OS Concepts |
|---|---|---|---|
| Huraira Adnan | F2024-0936 | Client-Side Limiter & CLI Controller | `fork`/`execvp`/`waitpid`, cgroups v2 |
| Ghulam Muhy Uddin | F2024-1004 | Server-Side Limiter & Network Control | cgroups v2, `SIGSTOP`/`SIGCONT`, `setpriority`/`sched_setaffinity`, `tc netem` |
| Muhammad Mujtaba Alam | F2024-0795 | Resource Recorder | `/proc` sampling into a 60 s ring buffer, Unix domain socket IPC |
| Umair Javed | F2024-1035 | Analyzer, Reports & Optional Viewer | `WIFSIGNALED`/`WTERMSIG`, JSON and JUnit XML reports |

## 3. Functional Requirements

**FR-1 Client limits.** The controller shall launch the client process with `fork`/`execvp`, place it in a cgroups v2 group with configurable `cpu.max` and `memory.max`, and collect its exit status with `waitpid`.

**FR-2 Server limits, pauses and network throttling.** The server limiter shall:
- apply cgroups v2 CPU and memory limits, a nice value (`setpriority`) and an optional CPU core pin (`sched_setaffinity`);
- inject random `SIGSTOP`/`SIGCONT` pauses from a user-supplied seed;
- throttle the network with `tc netem` profiles (`normal`, `slow-3g`, `lossy`) and always restore the interface afterwards.

**FR-3 Resource recording and `rbb mark`.** The recorder shall sample CPU, memory and I/O for the target PIDs from `/proc` into a 60-second ring buffer. When `rbb mark` is called, or a failure is detected, it shall save the buffer around that point. Components talk to the recorder over a Unix domain socket.

**FR-4 Verdict classification.** The analyzer shall combine the exit status (`WIFEXITED`, `WIFSIGNALED`/`WTERMSIG`) with the recorded resource data and classify each failure as *Environment Noise*, *Reproducible Low-Resource Bug* or *General Application Bug*.

**FR-5 Reports.** The analyzer shall write each verdict and its supporting data as a JSON report and a JUnit XML report, so the results can go into CI.

**FR-6 Replay.** A run shall be repeatable from its saved configuration: the same limits, network profile and pause seed. Replaying lets a team member confirm that a low-resource bug can be reproduced.

## 4. Non-Functional Requirements

**NFR-1 Platform.** Linux with cgroups v2, Ubuntu 22.04 or newer, C++17, built with CMake.

**NFR-2 Privileges.** cgroup and `tc` operations need root. When the tool runs without `sudo`, it shall print a clear warning, skip only the privileged steps and keep going (nice and affinity still apply). It shall not crash.

**NFR-3 Low overhead.** Recording and limiting shall not add noticeable load of their own. The aim is under 2% CPU for the recorder at its default sampling rate.

**NFR-4 Reproducibility.** All randomness, such as the pause schedule, shall come from a seeded `std::mt19937`, so the same seed gives the same sequence of pauses.

**NFR-5 Clean teardown.** On normal exit or error, the tool shall stop the child processes, remove the cgroups it created and reset any `tc` qdisc it installed.

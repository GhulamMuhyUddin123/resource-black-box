# Test Plan

## ServerLimiter

**Test driver:** `tests/test_server_limiter.cpp`
**Command:** `sudo ./build/test_server_limiter`
**Configuration:** `cpu_percent=50`, `memory_mb=128`, `nice_value=5`, `enable_random_pause=true`, `seed=42`
**Dummy server:** a `python3` script that prints `tick N` every 0.5 s

| ID | Test Case | Expected Result | Observed (Ubuntu run, PID 13639) | Status |
|---|---|---|---|---|
| TC-01 | cgroups v2 CPU and memory limits | `rbb_server_<pid>` is created, with `cpu.max="50000 100000"` and `memory.max=134217728` | `/sys/fs/cgroup/rbb_server_13639 cpu.max="50000 100000" memory.max=134217728` | PASS |
| TC-02 | Seeded `SIGSTOP`/`SIGCONT` random pause | The server is paused for 200–800 ms and then resumes; the schedule is fixed by the seed | `pausing server for 678 ms`; the ticks continue afterwards | PASS |
| TC-03 | `tc netem` `slow-3g` apply and reset | The netem qdisc is added on `lo`, then removed by `resetNetwork()` | `network profile 'slow-3g' applied on lo` … `network reset on lo` | PASS |
| TC-04 | Clean shutdown and `isRunning()` check | The server is stopped and reaped, the cgroup is removed, and `isRunning()` returns false | `server pid 13639 stopped`, `PASS: server limiter test finished cleanly` | PASS |

**Evidence:**

- Build: [evidence/test_server_limiter_pass.png](evidence/test_server_limiter_pass.png)
- Run output: [evidence/test_server_limiter_pass_2.png](evidence/test_server_limiter_pass_2.png)

## ClientLimiter

**Test driver:** `tests/test_client_limiter.cpp`
**Command:** `sudo ./build/test_client_limiter`

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-05 | Normal run under 50% CPU and 128 MB RAM | `rbb_client_<pid>` is created with `cpu.max="50000 100000"` and `memory.max=134217728`; the client exits with code 0 and no signal | `/sys/fs/cgroup/rbb_client_18204 cpu.max="50000 100000" memory.max=134217728`, `pid 18204 exited with code 0` | PASS |
| TC-06 | Timeout enforcement (`sleep 10`, 2 s timeout) | The client is stopped after 2 s and `timed_out == true` | `pid 18205 timed out after 2 s, terminating`, `killed by signal 15 (Terminated)` | PASS |

**Evidence:** build and run output in [evidence/test_client_limiter_pass.png](evidence/test_client_limiter_pass.png)

## ResourceRecorder

**Test driver:** `tests/test_resource_recorder.cpp`
**Command:** `sudo ./build/test_resource_recorder`

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-07 | Live `/proc` sampling | 5 samples taken 1 s apart, each with Timestamp, CPU %, RAM KB, Swap KB and RX/TX bytes | `Total samples: 5`; timestamps `1798291961`, `…962`, `…963` (1 s apart); e.g. `CPU: 0%`, `RAM: 3992 KB`, `Swap: 0 KB`, `RX: 274434492 bytes`, `TX: 45494667 bytes` | PASS |

**Evidence:** run output in [evidence/test_resource_recorder_pass.png](evidence/test_resource_recorder_pass.png)

## Analyzer & Reports

**Commands:** `./build/test_analyzer`, `./build/test_report`, `./build/test_host`

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-08 | Verdict classification | Application bug, low-resource bug and noise are told apart | All three verdicts printed as expected | PASS |
| TC-09 | Text report for a signal 11 failure | Shows result, verdict and reason | `was killed by signal 11`, `General Application Bug` | PASS |
| TC-10 | Host overload check (fake `/proc` data) | Quiet host gives 0, full RAM gives 1 | `quiet: 0`, `full: 1` | PASS |

**Evidence:** [evidence/test_analyzer_pass.png](evidence/test_analyzer_pass.png)

### Integration: ClientLimiter + ResourceRecorder + Analyzer

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-11 | CPU-heavy task at 10% CPU, 4 s timeout | Reproducible Low-Resource Bug | Timed out when limited, passed without limits, timed out again on replay | PASS |

**Evidence:** [evidence/test_analyzer_integration.png](evidence/test_analyzer_integration.png)

### Integration: ClientLimiter + ResourceRecorder + Analyzer

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-11 | CPU-heavy task at 10% CPU, 4 s timeout | Reproducible Low-Resource Bug | Timed out when limited, passed without limits, timed out again on replay | PASS |

**Evidence:** [evidence/test_analyzer_integration.png](evidence/test_analyzer_integration.png)

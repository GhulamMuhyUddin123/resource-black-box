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
| TC-07 | Live `/proc` sampling | 5 samples taken 1 s apart, each with Timestamp, CPU %, RAM KB, Swap KB and RX/TX bytes | `Total samples: 5`; timestamps `1798291961` to `1798291965` (1 s apart); e.g. `CPU: 0%`, `RAM: 3992 KB`, `Swap: 0 KB`, `RX: 274434492 bytes`, `TX: 45494667 bytes`; `TEST PASSED` | PASS |

**Evidence:** run output in [evidence/test_resource_recorder_pass.png](evidence/test_resource_recorder_pass.png) (samples 1–3) and [evidence/test_resource_recorder_pass2.png](evidence/test_resource_recorder_pass2.png) (samples 4–5 and `TEST PASSED`)

## Analyzer & Reports

**Commands:** `./build/test_analyzer`, `./build/test_report`, `./build/test_host` (or `ctest --test-dir build`)

After the audit, these three tests check their own results and exit non-zero on failure, and the verdict order changed (see TC-08). The screenshot below shows the earlier print-only version, so these rows need a fresh run.

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-08 | Verdict classification | 7 cases: Pass; Inconclusive with no evidence; fails without limits → General Application Bug; passes without limits but fails on replay → Reproducible Low-Resource Bug, **even under host pressure**; host pressure and not reproduced → Environment Noise; flaky with no pressure → Inconclusive | Earlier version: the three original verdicts printed as expected | Re-run |
| TC-09 | Report for a signal 11 failure, plus escaping | Text shows result, verdict and reason; JSON escapes `"` and `\`, with no raw newlines; XML escapes `<`, `&` and `"`; `failed_replay` not tried → `null` | Earlier version: `was killed by signal 11`, `General Application Bug` | Re-run |
| TC-10 | Host overload check (fake `/proc` data) | Quiet → 0; RAM > 90% → 1; swap +100 MB → 1; other processes busy → 1; busy, but it was the target → 0 | Earlier version: `quiet: 0`, `full: 1` | Re-run |

**Evidence (earlier version):** [evidence/test_analyzer_pass.png](evidence/test_analyzer_pass.png)

### Integration: ClientLimiter + ResourceRecorder + Analyzer

**Command:** `sudo ./build/rbb_analyze 10 256 4 python3 -c "sum(range(100000000))"`

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-11 | CPU-heavy task at 10% CPU, 4 s timeout | Reproducible Low-Resource Bug | PID 22467 (`cpu.max="10000 100000"`) timed out; baseline PID 22617 exited 0; replay PID 22669 timed out again | PASS |
| TC-12 | Memory-hungry task over a 64 MB limit | OOM kill (signal 9) under the limit, and pass without it → Reproducible Low-Resource Bug. `memory.swap.max=0` stops it swapping instead | — | Pending |
| TC-13 | Ctrl-C during a run | Client stopped and reaped; no `rbb_client_*` cgroup or `/tmp/rbb-*.sock` left behind; exit code 130 and no report | — | Pending |
| TC-14 | Crashing task (`kill -SEGV $$`) | Signal 11 with and without limits → General Application Bug | — | Pending |

**Evidence:** [evidence/test_analyzer_integration.png](evidence/test_analyzer_integration.png) (TC-11)

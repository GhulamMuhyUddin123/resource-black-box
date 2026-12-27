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

**Command:** `cd build && ctest --output-on-failure`

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-08 | Analyzer verdict logic (`test_analyzer` via `ctest`) | All assertions pass (General Application Bug, Reproducible Low-Resource Bug, Environment Noise) | `1/3 Test #1: analyzer ... Passed (0.01 sec)`; 100% pass, exit 0 | PASS |
| TC-09 | Report generation and escaping (`test_report` via `ctest`) | Valid JSON, JUnit XML and TXT output with proper escaping | `2/3 Test #2: report ... Passed (0.01 sec)`; 100% pass, exit 0 | PASS |
| TC-10 | Host overload detection (`test_host` via `ctest`) | Quiet host returns `0`, overloaded host returns `1` | `3/3 Test #3: host ... Passed (0.01 sec)`; 100% pass, exit 0 | PASS |

**Evidence (earlier print-only version):** [evidence/test_analyzer_pass.png](evidence/test_analyzer_pass.png)

### Integration: ClientLimiter + ResourceRecorder + Analyzer

| ID | Test Case | Expected Result | Observed (Ubuntu run) | Status |
|---|---|---|---|---|
| TC-11 | End-to-end CPU throttling: `sudo ./build/rbb_analyze 10 256 4 python3 -c "sum(range(100000000))"` | Times out under 10% CPU, passes without limits, times out again on replay | PID `20603` timed out (sig 15), baseline `20607` exited `0`, replay `20610` timed out (sig 15). Verdict: **Reproducible Low-Resource Bug** | PASS |
| TC-12 | End-to-end memory limit / OOM: `sudo ./build/rbb_analyze 100 64 20 python3 -c "x = b'x' * (200*1024*1024)"` | Killed by signal 9 under 64 MB (`memory.swap.max=0`), passes without limits, killed again on replay | PID `20619` killed (sig 9), baseline `20622` exited `0`, replay `20625` killed (sig 9). Verdict: **Reproducible Low-Resource Bug** | PASS |
| TC-13 | SIGINT / Ctrl-C cleanup: `sudo timeout -s INT 2 ./build/rbb_analyze 10 128 30 sleep 30; echo "exit=$?"` | Client stopped on SIGINT, no report written, no leftover cgroups or sockets | PID `24348` killed (sig 2), printed `interrupted: client stopped and cleaned up, no report written`, post-check `clean` (`timeout` returned `124`) | PASS |
| TC-14 | General application crash: `sudo ./build/rbb_analyze 50 128 5 sh -c 'kill -SEGV $$'` | Crashes with signal 11 both with and without resource limits | PIDs `20633`, `20656` and `20661` all killed by signal 11 (Segmentation fault). Verdict: **General Application Bug** | PASS |

**Additional Verified Runs (Ubuntu VM, `main` @ `2fdd46c`):**
- **Environment Noise:** Loaded all cores with `yes` loops and ran `rbb_analyze` on a one-shot failing script → PID `20697` exited `1`, baseline `20702` & replay `20707` exited `0` → Verdict: **Environment Noise**.
- **Pass Case:** `sudo ./build/rbb_analyze 50 128 5 true` → PID `20720` exited `0` → Verdict: **Pass**.

**Evidence (earlier TC-11 run, before `2fdd46c`):** [evidence/test_analyzer_integration.png](evidence/test_analyzer_integration.png)

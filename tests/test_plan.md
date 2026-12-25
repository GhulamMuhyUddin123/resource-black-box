# Test Plan — ServerLimiter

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

## Evidence

- Build: [evidence/test_server_limiter_pass.png](evidence/test_server_limiter_pass.png)
- Run output: [evidence/test_server_limiter_pass_2.png](evidence/test_server_limiter_pass_2.png)

# Architecture — Resource Black Box

## 1. System Flow

```
                    +---------------------------+
                    |   Controller (rbb CLI)    |
                    |   config, seed, profile   |
                    +-------------+-------------+
                                  |
                +-----------------+-----------------+
                |                                   |
                v                                   v
     +---------------------+            +------------------------+
     |   ClientLimiter     |            |     ServerLimiter      |
     |  cgroup, fork/exec  |            | cgroup, nice, affinity |
     |                     |            | SIGSTOP/CONT, tc netem |
     +----------+----------+            +-----------+------------+
                |                                   |
                v                                   v
     +---------------------+   network  +------------------------+
     |   Client process    | <--------> |     Server process     |
     +----------+----------+   (lo)     +-----------+------------+
                |                                   |
                +-----------------+-----------------+
                                  |  /proc/<pid>/* sampling
                                  v
                    +---------------------------+
                    |     ResourceRecorder      |
                    |   60 s ring buffer        |
                    |   Unix socket (rbb mark)  |
                    +-------------+-------------+
                                  |  snapshot + exit status
                                  v
                    +---------------------------+
                    |    Analyzer & Reports     |
                    |  verdict -> JSON / JUnit  |
                    +---------------------------+
```

The diagram shows the target design. In the current code, `rbb_analyze` plays the Controller role for the **client side only**:

1. Run the command under `ClientLimiter` with the given CPU, memory and timeout limits, while a `ResourceRecorder` samples its PID once a second. Write the buffer to `snapshot.csv`.
2. If that run failed, run it again **without limits** (`snapshot_baseline.csv`), then **replay** it with the same limits (`snapshot_replay.csv`).
3. Compare host-wide `/proc/stat` and `/proc/meminfo` from before and after the first run (`HostCheck`) to see whether something other than the target overloaded the machine.
4. Classify the result (`Analyzer`) and write `report.json`, `report.xml` (JUnit) and `report.txt` (`Report`).

On Ctrl-C or SIGTERM, `rbb_analyze` sends SIGTERM to the running client (SIGKILL on a second signal). It then lets the normal path reap the client, remove its cgroup and unlink the recorder socket, and exits with 130 without writing a report. Children are also started with `PR_SET_PDEATHSIG`, so they do not outlive a controller that is killed outright.

Not wired in yet: `ServerLimiter` and network profiles are tested on their own (`test_server_limiter`) but not driven by `rbb_analyze`. The recorder's `mark` command over its Unix socket (`/tmp/rbb-<pid>.sock`) returns the buffer as JSON, but there is no `rbb mark` client program. Replay is an immediate re-run, not a run loaded from a saved configuration.

## 2. ServerLimiter Design

Files: `include/ServerLimiter.hpp`, `src/ServerLimiter.cpp`

- **Limits before the first instruction.** `startServer()` creates a pipe and forks. The child blocks on the pipe. Meanwhile the parent creates `/sys/fs/cgroup/rbb_server_<pid>`, writes `cpu.max` (quota/period over a 100 ms period) and `memory.max`, and moves the child's PID into `cgroup.procs`. Only then does the parent write to the pipe. The child then applies `setpriority` and, if `cpu_core >= 0`, `sched_setaffinity`, and calls `execvp`. So the server never runs outside its limits.
- **Seeded pauses.** When `enable_random_pause` is set, a background `std::thread` uses `std::mt19937(seed)` to pick a gap of 1–3 s and a pause of 200–800 ms. It sends `SIGSTOP`, waits, then sends `SIGCONT`. It waits on a condition variable, so shutdown can wake it immediately. The same seed always gives the same pause schedule.
- **Network control.** The `tc` command is run directly with `fork`/`execvp`, not through a shell. Every profile first deletes the existing root qdisc, then adds `netem`:
  - `normal`: reset only
  - `slow-3g`: `delay 200ms 50ms`
  - `lossy`: `delay 100ms loss 10%`
- **Status check.** `isRunning()` uses `waitid(P_PID, pid, ..., WEXITED | WNOHANG | WNOWAIT)`. This checks whether the child has exited without reaping it, so the method can stay `const`.
- **Clean shutdown.** `stopServer()`, which the destructor also calls, works in this order:
  1. join the pause thread;
  2. send `SIGCONT` (a stopped process cannot handle `SIGTERM`), then `SIGTERM`;
  3. if the server is still alive after 3 s, send `SIGKILL`;
  4. reap it with `waitpid`;
  5. reset the qdisc and `rmdir` the cgroup.
- **Hard memory limit.** When `memory_mb > 0`, `memory.swap.max` is set to `0` (where the kernel provides it), so the process is OOM-killed at the limit instead of swapping past it. `ClientLimiter` does the same.
- **Note on `lo`.** netem on `lo` delays all loopback traffic on the host. If `test_server_limiter` is killed before it cleans up, remove the rule by hand with `sudo tc qdisc del dev lo root`.
- **Without root.** cgroup and `tc` steps print a warning and are skipped. Everything else still runs.

## 3. Verdict Classification

| Verdict | Rule |
|---|---|
| **Environment Noise** | The failure matches resource pressure that the tool did not inject, such as host CPU steal or an unrelated memory spike. It does not happen again when the run is replayed with the same seed and limits. |
| **Reproducible Low-Resource Bug** | The failure happens again when the run is replayed under the same limits, profile and seed, and goes away without them. Typical signs: an OOM kill (`SIGKILL` near `memory.max`), timeouts under `slow-3g`/`lossy`, or a crash during an injected pause. |
| **General Application Bug** | The failure happens with or without the limits, for example a `SIGSEGV`/`SIGABRT` seen through `WIFSIGNALED`/`WTERMSIG`, or a non-zero exit while resource usage is normal. |

`Analyzer::classify()` applies these rules in order. A run counts as failed if it timed out, was killed by a signal, or exited non-zero.

1. Did not fail → **Pass**
2. Failed without limits too → **General Application Bug**
3. Passed without limits and failed again on replay → **Reproducible Low-Resource Bug**. This holds even if the host was busy during the first run, because the replay reproduced it.
4. Host was overloaded during the first run → **Environment Noise**
5. Anything else (for example, failed once and then passed both the baseline and the replay with no host pressure seen) → **Inconclusive**

`HostCheck` reports the host as overloaded if any of these is true: host RAM use above 90%; host swap grew by more than 50 MB during the run; or host CPU busy time, minus the target's own share, above 50%. If a baseline or replay run cannot be started, that piece of evidence is left out rather than counted as a failure.

In the JUnit report, Environment Noise is written as `<skipped>`. Every other non-Pass verdict, including Inconclusive, is written as `<failure>`.

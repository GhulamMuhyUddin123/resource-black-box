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

The Controller reads the run configuration and starts both limiters. The two target processes run under their limits while the Recorder samples them from `/proc`. When a failure happens, or `rbb mark` is called, the Recorder saves its buffer. The Analyzer then reads that snapshot together with the exit status and writes the verdict.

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
- **Without root.** cgroup and `tc` steps print a warning and are skipped. Everything else still runs.

## 3. Verdict Classification

| Verdict | Rule |
|---|---|
| **Environment Noise** | The failure matches resource pressure that the tool did not inject, such as host CPU steal or an unrelated memory spike. It does not happen again when the run is replayed with the same seed and limits. |
| **Reproducible Low-Resource Bug** | The failure happens again when the run is replayed under the same limits, profile and seed, and goes away without them. Typical signs: an OOM kill (`SIGKILL` near `memory.max`), timeouts under `slow-3g`/`lossy`, or a crash during an injected pause. |
| **General Application Bug** | The failure happens with or without the limits, for example a `SIGSEGV`/`SIGABRT` seen through `WIFSIGNALED`/`WTERMSIG`, or a non-zero exit while resource usage is normal. |

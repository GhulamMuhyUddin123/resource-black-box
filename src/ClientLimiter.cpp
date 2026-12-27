#include "ClientLimiter.hpp"

#include <fcntl.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>

namespace {

const char* kCgroupRoot = "/sys/fs/cgroup";
const long kCpuPeriodUs = 100000;
const auto kGracePeriod = std::chrono::seconds(2);

bool writeFile(const std::string& path, const std::string& value) {
    int fd = open(path.c_str(), O_WRONLY);
    if (fd < 0) {
        return false;
    }
    ssize_t written = write(fd, value.c_str(), value.size());
    close(fd);
    return written == static_cast<ssize_t>(value.size());
}

// Polls waitpid() until the child exits or the timeout expires.
// Returns the pid once reaped, 0 on timeout, -1 on error (like waitpid itself).
pid_t waitWithTimeout(pid_t pid, int* status, std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (true) {
        pid_t result = waitpid(pid, status, WNOHANG);
        if (result != 0) {
            return result;
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

// Sends SIGTERM, then SIGKILL if the child is still alive after the grace period.
void terminateChild(pid_t pid, int* status) {
    kill(pid, SIGTERM);
    if (waitWithTimeout(pid, status, kGracePeriod) == 0) {
        std::cerr << "[client] pid " << pid << " ignored SIGTERM, sending SIGKILL\n";
        kill(pid, SIGKILL);
        waitpid(pid, status, 0);
    }
}

}  // namespace

ClientLimiter::~ClientLimiter() {
    stopClient();
}

ClientResult ClientLimiter::runClient(const std::vector<std::string>& command,
                                      const ClientConfig& config) {
    if (startClient(command, config) < 0) {
        return ClientResult{};
    }
    return waitForClient(config.timeout_sec);
}

pid_t ClientLimiter::startClient(const std::vector<std::string>& command,
                                 const ClientConfig& config) {
    if (command.empty()) {
        std::cerr << "[client] empty command\n";
        return -1;
    }
    if (isRunning()) {
        std::cerr << "[client] a client is already running (pid " << pid_ << ")\n";
        return -1;
    }

    // Build argv before fork so the child does no allocation.
    std::vector<char*> argv;
    for (const auto& arg : command) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    // The child blocks on this pipe until the parent has placed it in the cgroup,
    // so the limits are in force before the client's first instruction.
    int sync_pipe[2];
    if (pipe(sync_pipe) < 0) {
        perror("pipe");
        return -1;
    }

    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(sync_pipe[0]);
        close(sync_pipe[1]);
        return -1;
    }

    if (pid == 0) {
        close(sync_pipe[1]);
        char go;
        if (read(sync_pipe[0], &go, 1) != 1) {
            _exit(1);
        }
        close(sync_pipe[0]);

        // Do not outlive the controller if it is killed (e.g. SIGKILL).
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) {
            _exit(1);
        }

        if (config.nice_value != 0 &&
            setpriority(PRIO_PROCESS, 0, config.nice_value) < 0) {
            perror("[client] setpriority");
        }

        execvp(argv[0], argv.data());
        perror("[client] execvp");
        _exit(127);
    }

    close(sync_pipe[0]);
    pid_ = pid;
    setupCgroup(pid, config);

    if (write(sync_pipe[1], "x", 1) != 1) {
        perror("[client] sync write");
    }
    close(sync_pipe[1]);

    std::cout << "[client] started client pid " << pid << "\n";
    return pid;
}

ClientResult ClientLimiter::waitForClient(int timeout_sec) {
    ClientResult result;
    result.pid = pid_;
    if (pid_ <= 0) {
        return result;
    }

    int status = 0;
    pid_t reaped;
    if (timeout_sec > 0) {
        reaped = waitWithTimeout(pid_, &status, std::chrono::seconds(timeout_sec));
        if (reaped == 0) {
            std::cout << "[client] pid " << pid_ << " timed out after " << timeout_sec
                      << " s, terminating\n";
            result.timed_out = true;
            terminateChild(pid_, &status);
            reaped = pid_;
        }
    } else {
        while ((reaped = waitpid(pid_, &status, 0)) < 0 && errno == EINTR) {
        }
    }

    if (reaped < 0) {
        perror("[client] waitpid");
    } else if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
        std::cout << "[client] pid " << pid_ << " exited with code " << result.exit_code << "\n";
    } else if (WIFSIGNALED(status)) {
        result.killed_by_signal = true;
        result.term_signal = WTERMSIG(status);
        std::cout << "[client] pid " << pid_ << " killed by signal " << result.term_signal
                  << " (" << strsignal(result.term_signal) << ")\n";
    }

    pid_ = -1;
    removeCgroup();
    return result;
}

void ClientLimiter::stopClient() {
    if (pid_ > 0) {
        int status = 0;
        terminateChild(pid_, &status);
        std::cout << "[client] client pid " << pid_ << " stopped\n";
        pid_ = -1;
    }
    removeCgroup();
}

bool ClientLimiter::isRunning() const {
    if (pid_ <= 0) {
        return false;
    }
    // WNOWAIT peeks at the child's state without reaping it.
    siginfo_t info{};
    if (waitid(P_PID, pid_, &info, WEXITED | WNOHANG | WNOWAIT) < 0) {
        return false;
    }
    return info.si_pid == 0;
}

bool ClientLimiter::setupCgroup(pid_t pid, const ClientConfig& config) {
    if (geteuid() != 0) {
        std::cerr << "[client] warning: not root, skipping cgroup limits "
                     "(nice still applies)\n";
        return false;
    }

    // Make sure the cpu and memory controllers are available to child cgroups.
    writeFile(std::string(kCgroupRoot) + "/cgroup.subtree_control", "+cpu +memory");

    std::string path = std::string(kCgroupRoot) + "/rbb_client_" + std::to_string(pid);
    if (mkdir(path.c_str(), 0755) < 0 && errno != EEXIST) {
        std::cerr << "[client] warning: cannot create " << path << ": "
                  << strerror(errno) << "\n";
        return false;
    }
    cgroup_path_ = path;

    std::string cpu_max = "max " + std::to_string(kCpuPeriodUs);
    if (config.cpu_percent > 0 && config.cpu_percent < 100) {
        long quota = kCpuPeriodUs * config.cpu_percent / 100;
        cpu_max = std::to_string(quota) + " " + std::to_string(kCpuPeriodUs);
    }
    if (!writeFile(path + "/cpu.max", cpu_max)) {
        std::cerr << "[client] warning: failed to set cpu.max\n";
    }

    std::string mem_max = "max";
    if (config.memory_mb > 0) {
        mem_max = std::to_string(static_cast<long long>(config.memory_mb) * 1024 * 1024);
    }
    if (!writeFile(path + "/memory.max", mem_max)) {
        std::cerr << "[client] warning: failed to set memory.max\n";
    }

    // memory.max alone only caps RAM: the client could still swap past it, which
    // hides OOM bugs and shows up as host swap growth. Make the limit hard.
    std::string swap_max = path + "/memory.swap.max";
    if (config.memory_mb > 0 && access(swap_max.c_str(), F_OK) == 0 &&
        !writeFile(swap_max, "0")) {
        std::cerr << "[client] warning: failed to set memory.swap.max\n";
    }

    if (!writeFile(path + "/cgroup.procs", std::to_string(pid))) {
        std::cerr << "[client] warning: failed to move pid into cgroup\n";
        return false;
    }

    std::cout << "[client] cgroup " << path << " cpu.max=\"" << cpu_max
              << "\" memory.max=" << mem_max << "\n";
    return true;
}

void ClientLimiter::removeCgroup() {
    if (cgroup_path_.empty()) {
        return;
    }
    if (rmdir(cgroup_path_.c_str()) < 0) {
        std::cerr << "[client] warning: cannot remove " << cgroup_path_ << ": "
                  << strerror(errno) << "\n";
    }
    cgroup_path_.clear();
}

#include "ServerLimiter.hpp"

#include <fcntl.h>
#include <sched.h>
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
#include <random>

namespace {

const char* kCgroupRoot = "/sys/fs/cgroup";
const long kCpuPeriodUs = 100000;

bool writeFile(const std::string& path, const std::string& value) {
    int fd = open(path.c_str(), O_WRONLY);
    if (fd < 0) {
        return false;
    }
    ssize_t written = write(fd, value.c_str(), value.size());
    close(fd);
    return written == static_cast<ssize_t>(value.size());
}

// Runs a command (no shell) and returns true if it exited with status 0.
bool runCommand(const std::vector<std::string>& args, bool quiet) {
    std::vector<char*> argv;
    for (const auto& arg : args) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return false;
    }
    if (pid == 0) {
        if (quiet) {
            int devnull = open("/dev/null", O_WRONLY);
            if (devnull >= 0) {
                dup2(devnull, STDOUT_FILENO);
                dup2(devnull, STDERR_FILENO);
                close(devnull);
            }
        }
        execvp(argv[0], argv.data());
        _exit(127);
    }

    int status = 0;
    if (waitpid(pid, &status, 0) < 0) {
        return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

// Polls for the child to exit; returns false if it is still alive after the timeout.
bool waitForExit(pid_t pid, std::chrono::milliseconds timeout) {
    auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        pid_t result = waitpid(pid, nullptr, WNOHANG);
        if (result == pid || (result < 0 && errno == ECHILD)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

}  // namespace

ServerLimiter::~ServerLimiter() {
    stopServer();
}

pid_t ServerLimiter::startServer(const std::vector<std::string>& command,
                                 const ServerConfig& config) {
    if (command.empty()) {
        std::cerr << "[limiter] empty command\n";
        return -1;
    }
    if (isRunning()) {
        std::cerr << "[limiter] a server is already running (pid " << pid_ << ")\n";
        return -1;
    }

    // Build argv before fork so the child does no allocation.
    std::vector<char*> argv;
    for (const auto& arg : command) {
        argv.push_back(const_cast<char*>(arg.c_str()));
    }
    argv.push_back(nullptr);

    // The child blocks on this pipe until the parent has placed it in the cgroup,
    // so the limits are in force before the server's first instruction.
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
            perror("[limiter] setpriority");
        }

        if (config.cpu_core >= 0) {
            cpu_set_t set;
            CPU_ZERO(&set);
            CPU_SET(config.cpu_core, &set);
            if (sched_setaffinity(0, sizeof(set), &set) < 0) {
                perror("[limiter] sched_setaffinity");
            }
        }

        execvp(argv[0], argv.data());
        perror("[limiter] execvp");
        _exit(127);
    }

    close(sync_pipe[0]);
    pid_ = pid;
    setupCgroup(pid, config);

    if (write(sync_pipe[1], "x", 1) != 1) {
        perror("[limiter] sync write");
    }
    close(sync_pipe[1]);

    if (config.net_profile != "normal") {
        applyNetworkProfile(config.net_profile, config.interface_name);
    }

    if (config.enable_random_pause) {
        pausing_ = true;
        pause_thread_ = std::thread(&ServerLimiter::pauseLoop, this, config.seed);
    }

    std::cout << "[limiter] started server pid " << pid << "\n";
    return pid;
}

bool ServerLimiter::setupCgroup(pid_t pid, const ServerConfig& config) {
    if (geteuid() != 0) {
        std::cerr << "[limiter] warning: not root, skipping cgroup limits "
                     "(nice/affinity still apply)\n";
        return false;
    }

    // Make sure the cpu and memory controllers are available to child cgroups.
    writeFile(std::string(kCgroupRoot) + "/cgroup.subtree_control", "+cpu +memory");

    std::string path = std::string(kCgroupRoot) + "/rbb_server_" + std::to_string(pid);
    if (mkdir(path.c_str(), 0755) < 0 && errno != EEXIST) {
        std::cerr << "[limiter] warning: cannot create " << path << ": "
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
        std::cerr << "[limiter] warning: failed to set cpu.max\n";
    }

    std::string mem_max = "max";
    if (config.memory_mb > 0) {
        mem_max = std::to_string(static_cast<long long>(config.memory_mb) * 1024 * 1024);
    }
    if (!writeFile(path + "/memory.max", mem_max)) {
        std::cerr << "[limiter] warning: failed to set memory.max\n";
    }

    // memory.max alone only caps RAM; without this the server could swap past it.
    std::string swap_max = path + "/memory.swap.max";
    if (config.memory_mb > 0 && access(swap_max.c_str(), F_OK) == 0 &&
        !writeFile(swap_max, "0")) {
        std::cerr << "[limiter] warning: failed to set memory.swap.max\n";
    }

    if (!writeFile(path + "/cgroup.procs", std::to_string(pid))) {
        std::cerr << "[limiter] warning: failed to move pid into cgroup\n";
        return false;
    }

    std::cout << "[limiter] cgroup " << path << " cpu.max=\"" << cpu_max
              << "\" memory.max=" << mem_max << "\n";
    return true;
}

void ServerLimiter::removeCgroup() {
    if (cgroup_path_.empty()) {
        return;
    }
    if (rmdir(cgroup_path_.c_str()) < 0) {
        std::cerr << "[limiter] warning: cannot remove " << cgroup_path_ << ": "
                  << strerror(errno) << "\n";
    }
    cgroup_path_.clear();
}

void ServerLimiter::pauseLoop(int seed) {
    std::mt19937 rng(static_cast<unsigned>(seed));
    std::uniform_int_distribution<int> gap_ms(1000, 3000);
    std::uniform_int_distribution<int> pause_ms(200, 800);
    auto stopped = [this] { return !pausing_; };

    std::unique_lock<std::mutex> lock(pause_mutex_);
    while (pausing_) {
        if (pause_cv_.wait_for(lock, std::chrono::milliseconds(gap_ms(rng)), stopped)) {
            break;
        }

        int duration = pause_ms(rng);
        std::cout << "[limiter] pausing server for " << duration << " ms\n";
        kill(pid_, SIGSTOP);
        bool stop = pause_cv_.wait_for(lock, std::chrono::milliseconds(duration), stopped);
        kill(pid_, SIGCONT);
        if (stop) {
            break;
        }
    }
}

void ServerLimiter::stopPauseThread() {
    {
        std::lock_guard<std::mutex> lock(pause_mutex_);
        pausing_ = false;
    }
    pause_cv_.notify_all();
    if (pause_thread_.joinable()) {
        pause_thread_.join();
    }
}

bool ServerLimiter::applyNetworkProfile(const std::string& profile, const std::string& iface) {
    std::vector<std::string> args = {"tc", "qdisc", "add", "dev", iface, "root", "netem"};
    if (profile == "slow-3g") {
        args.insert(args.end(), {"delay", "200ms", "50ms"});
    } else if (profile == "lossy") {
        args.insert(args.end(), {"delay", "100ms", "loss", "10%"});
    } else if (profile != "normal") {
        std::cerr << "[limiter] unknown network profile '" << profile << "'\n";
        return false;
    }

    resetNetwork(iface);
    if (profile == "normal") {
        return true;
    }

    if (!runCommand(args, false)) {
        std::cerr << "[limiter] warning: tc netem failed on " << iface
                  << (geteuid() != 0 ? " (needs root)" : "") << "\n";
        return false;
    }

    active_iface_ = iface;
    std::cout << "[limiter] network profile '" << profile << "' applied on " << iface << "\n";
    return true;
}

void ServerLimiter::resetNetwork(const std::string& iface) {
    // Fails harmlessly when no qdisc is installed, so its output is discarded.
    runCommand({"tc", "qdisc", "del", "dev", iface, "root"}, true);
    if (active_iface_ == iface) {
        active_iface_.clear();
        std::cout << "[limiter] network reset on " << iface << "\n";
    }
}

void ServerLimiter::stopServer() {
    stopPauseThread();

    if (pid_ > 0) {
        // A stopped process cannot handle SIGTERM, so wake it first.
        kill(pid_, SIGCONT);
        kill(pid_, SIGTERM);
        if (!waitForExit(pid_, std::chrono::seconds(3))) {
            std::cerr << "[limiter] server ignored SIGTERM, sending SIGKILL\n";
            kill(pid_, SIGKILL);
            waitpid(pid_, nullptr, 0);
        }
        std::cout << "[limiter] server pid " << pid_ << " stopped\n";
        pid_ = -1;
    }

    if (!active_iface_.empty()) {
        resetNetwork(active_iface_);
    }
    removeCgroup();
}

bool ServerLimiter::isRunning() const {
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

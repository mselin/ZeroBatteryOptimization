/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "helper_client.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace platform {
namespace {

// Both programs are named by their full path, so PATH decides nothing. The
// helper's path is the one the sudoers rule allows (packaging/sudoers).
constexpr const char* kInstalledHelper = "/usr/libexec/zero-battery-opt/zbo-helper";
constexpr const char* kSudo = "/usr/bin/sudo";

// The limits of one run: how much of its output is kept, how long it may take,
// how often the wait looks up to see whether the app is closing, and how long
// a helper that was given up gets to end (kReapTries times kReapStepMs).
constexpr std::size_t kMaxOutput = 16 * 1024;
constexpr int kTimeoutMs = 120 * 1000;
constexpr int kPollStepMs = 250;
constexpr int kReapTries = 20;
constexpr int kReapStepMs = 100;

} // namespace

HelperClient::HelperClient() : helper_path_(kInstalledHelper), timeout_ms_(kTimeoutMs) {
#if USE_DESKTOP
    use_sudo_ = false;
    if (const char* override_path = std::getenv("ZBO_HELPER")) {
        helper_path_ = override_path;
    }
    if (const char* override_timeout = std::getenv("ZBO_HELPER_TIMEOUT_MS")) {
        const int parsed = std::atoi(override_timeout);
        if (parsed > 0) {
            timeout_ms_ = parsed;
        }
    }
#endif
    worker_ = std::thread([this] { worker_loop(); });
}

HelperClient::~HelperClient() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        requests_.clear();
    }
    abort_.store(true);
    wake_.notify_all();
    if (const int pid = child_pid_.load(); pid > 0) {
        kill(pid, SIGTERM);
    }
    if (worker_.joinable()) {
        worker_.join();
    }
}

void HelperClient::submit(int tag, std::vector<std::string> args, bool privileged) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        requests_.push_back(Request{tag, std::move(args), privileged});
    }
    pending_.fetch_add(1);
    wake_.notify_one();
}

bool HelperClient::poll(HelperResult& result) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (results_.empty()) {
        return false;
    }
    result = std::move(results_.front());
    results_.pop_front();
    pending_.fetch_sub(1);
    return true;
}

void HelperClient::worker_loop() {
    while (true) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !requests_.empty(); });
            if (stopping_) {
                return;
            }
            request = std::move(requests_.front());
            requests_.pop_front();
        }
        HelperResult result = run(request);
        std::lock_guard<std::mutex> lock(mutex_);
        results_.push_back(std::move(result));
    }
}

namespace {

// On the device the helper gets a small environment of fixed values and
// nothing of the app's own, so no variable of the user's session reaches a
// program that may run as root.
std::vector<std::string> child_environment() {
    std::vector<std::string> env = {
        "PATH=/usr/sbin:/usr/bin:/sbin:/bin",
        "LANG=C",
        "LC_ALL=C",
    };
#if USE_DESKTOP
    // The simulator talks to tools/mock-helper, which keeps its state where
    // the ZBO_* variables point.
    for (char** entry = environ; entry && *entry; ++entry) {
        if (std::strncmp(*entry, "ZBO_", 4) == 0) {
            env.emplace_back(*entry);
        }
    }
#endif
    return env;
}

// execve() wants arrays of pointers that end with a null pointer. The pointers
// are into `strings`, which has to outlive them.
std::vector<char*> to_argv(std::vector<std::string>& strings) {
    std::vector<char*> pointers;
    pointers.reserve(strings.size() + 1);
    for (auto& value : strings) {
        pointers.push_back(value.data());
    }
    pointers.push_back(nullptr);
    return pointers;
}

// Called in the child between fork() and execve(): the helper, which may run
// as root, gets stdin, stdout and stderr and nothing else. Descriptors that
// LVGL, SDL or a library opened without O_CLOEXEC (framebuffer, input
// devices, sockets) stay with the app. Only raw system calls are made here.
void close_inherited_descriptors(int limit) {
#ifdef SYS_close_range
    if (syscall(SYS_close_range, 3U, ~0U, 0U) == 0) {
        return;
    }
#endif
    for (int descriptor = 3; descriptor < limit; ++descriptor) {
        close(descriptor);
    }
}

} // namespace

// One run, from start to result, on the worker thread. In this order:
//
//   1. Collect helpers that an earlier run gave up and that have ended since.
//   2. Build the command line and the environment. Everything the child needs
//      is ready before fork(), because the app has threads, and after fork()
//      in such a process only async-signal-safe calls are allowed.
//   3. fork() and execve(), with a pipe that carries the child's stdout and
//      stderr back.
//   4. Read the pipe until the child closes it, the time is up or the app is
//      closing, in short waits so that the last of these is noticed soon.
//   5. Collect the child. One that was given up is sent SIGTERM and gets a
//      short while to end; if it does not, it goes on the list for step 1.
HelperResult HelperClient::run(const Request& request) {
    // Collect helpers that outlived an earlier timeout.
    abandoned_.erase(std::remove_if(abandoned_.begin(),
                                    abandoned_.end(),
                                    [](pid_t old) {
                                        const pid_t done = waitpid(old, nullptr, WNOHANG);
                                        return done == old || (done < 0 && errno != EINTR);
                                    }),
                     abandoned_.end());
    HelperResult result;
    result.tag = request.tag;

    std::vector<std::string> command;
    if (request.privileged && use_sudo_) {
        command = {kSudo, "-n", "--", helper_path_};
    } else {
        command = {helper_path_};
    }
    command.insert(command.end(), request.args.begin(), request.args.end());
    auto environment = child_environment();
    // Everything the child needs is prepared before fork(): after it, only
    // async-signal-safe calls are allowed in a threaded process.
    auto argv = to_argv(command);
    auto envp = to_argv(environment);

    // Upper bound for the fallback in close_inherited_descriptors(), read here
    // because getrlimit() is not on the async-signal-safe list.
    int descriptor_limit = 1024;
    rlimit limit{};
    if (getrlimit(RLIMIT_NOFILE, &limit) == 0 && limit.rlim_cur != RLIM_INFINITY) {
        descriptor_limit = static_cast<int>(std::min<rlim_t>(limit.rlim_cur, 65536));
    }

    int pipe_fds[2];
    if (pipe2(pipe_fds, O_CLOEXEC) != 0) {
        result.output = std::string("pipe: ") + std::strerror(errno);
        return result;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        result.output = std::string("fork: ") + std::strerror(errno);
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return result;
    }
    if (pid == 0) {
        const int null_fd = open("/dev/null", O_RDONLY);
        if (null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
        }
        dup2(pipe_fds[1], STDOUT_FILENO);
        dup2(pipe_fds[1], STDERR_FILENO);
        close_inherited_descriptors(descriptor_limit);
        execve(argv[0], argv.data(), envp.data());
        _exit(127);
    }

    close(pipe_fds[1]);
    child_pid_.store(pid);

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms_);
    bool timed_out = false;
    char buffer[1024];
    while (true) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   deadline - std::chrono::steady_clock::now())
                                   .count();
        if (remaining <= 0 || abort_.load()) {
            timed_out = true;
            break;
        }
        // Short slices, so that shutting the app down is noticed promptly.
        pollfd descriptor{pipe_fds[0], POLLIN, 0};
        const int ready =
            ::poll(&descriptor, 1, static_cast<int>(std::min<long long>(remaining, kPollStepMs)));
        if (ready == 0 || (ready < 0 && errno == EINTR)) {
            continue;
        }
        if (ready < 0) {
            break;
        }
        const ssize_t count = read(pipe_fds[0], buffer, sizeof(buffer));
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            break;
        }
        if (result.output.size() < kMaxOutput) {
            result.output.append(buffer,
                                 std::min<std::size_t>(static_cast<std::size_t>(count),
                                                       kMaxOutput - result.output.size()));
        }
    }
    close(pipe_fds[0]);

    // The child runs as root under sudo, so the signal may be refused (EPERM).
    // Never wait for it without a limit: a helper that hangs must not hang the app.
    int status = 0;
    bool reaped = false;
    if (timed_out) {
        kill(pid, SIGTERM);
        for (int tries = 0; tries < kReapTries && !reaped; ++tries) {
            const pid_t done = waitpid(pid, &status, WNOHANG);
            if (done == pid || (done < 0 && errno != EINTR)) {
                reaped = true;
            }
            else {
                std::this_thread::sleep_for(std::chrono::milliseconds(kReapStepMs));
            }
        }
        if (!reaped) {
            abandoned_.push_back(pid);
        }
    }
    else {
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
        }
        reaped = true;
    }
    child_pid_.store(0);

    if (timed_out) {
        result.exit_code = -2;
    } else if (WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    }
    return result;
}

} // namespace platform

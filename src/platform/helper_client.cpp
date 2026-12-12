/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "helper_client.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace platform {
namespace {

constexpr const char* kInstalledHelper = "/usr/libexec/zero-battery-opt/zbo-helper";
constexpr const char* kSudo = "/usr/bin/sudo";
constexpr std::size_t kMaxOutput = 16 * 1024;
constexpr int kTimeoutMs = 120 * 1000;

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

std::vector<char*> to_argv(std::vector<std::string>& strings) {
    std::vector<char*> pointers;
    pointers.reserve(strings.size() + 1);
    for (auto& value : strings) {
        pointers.push_back(value.data());
    }
    pointers.push_back(nullptr);
    return pointers;
}

} // namespace

HelperClient::HelperClient() : helper_path_(kInstalledHelper) {
#if USE_DESKTOP
    use_sudo_ = false;
    if (const char* override_path = std::getenv("ZBO_HELPER")) {
        helper_path_ = override_path;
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

HelperResult HelperClient::run(const Request& request) {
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
        execve(argv[0], argv.data(), envp.data());
        _exit(127);
    }

    close(pipe_fds[1]);
    child_pid_.store(pid);

    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(kTimeoutMs);
    bool timed_out = false;
    char buffer[1024];
    while (true) {
        const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   deadline - std::chrono::steady_clock::now())
                                   .count();
        if (remaining <= 0) {
            timed_out = true;
            break;
        }
        pollfd descriptor{pipe_fds[0], POLLIN, 0};
        const int ready = ::poll(&descriptor, 1, static_cast<int>(remaining));
        if (ready < 0 && errno == EINTR) {
            continue;
        }
        if (ready <= 0) {
            timed_out = ready == 0;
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

    if (timed_out) {
        kill(pid, SIGTERM);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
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

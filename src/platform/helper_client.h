/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Runs zbo-helper off the UI thread. Read-only "status" runs the helper
 * directly; everything else goes through `sudo -n` and the package's sudoers
 * rule, which allows exactly that one binary. Nothing is passed through a
 * shell, and the helper validates its own arguments again.
 */

#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace platform {

struct HelperResult {
    int tag{0};
    int exit_code{-1}; // -1: could not run, -2: timed out
    std::string output; // stdout and stderr, capped
};

class HelperClient {
public:
    HelperClient();
    ~HelperClient();

    HelperClient(const HelperClient&) = delete;
    HelperClient& operator=(const HelperClient&) = delete;

    // Queues `zbo-helper <args...>`; results come back in order through poll().
    void submit(int tag, std::vector<std::string> args, bool privileged);
    bool poll(HelperResult& result);
    bool busy() const { return pending_.load() > 0; }

private:
    struct Request {
        int tag;
        std::vector<std::string> args;
        bool privileged;
    };

    void worker_loop();
    HelperResult run(const Request& request);

    std::string helper_path_;
    bool use_sudo_{true};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Request> requests_;
    std::deque<HelperResult> results_;
    std::atomic<int> pending_{0};
    std::atomic<int> child_pid_{0};
    std::atomic<bool> abort_{false};
    std::vector<int> abandoned_; // worker thread only
    bool stopping_{false};
    std::thread worker_;
};

} // namespace platform

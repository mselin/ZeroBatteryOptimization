/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Runs zbo-helper for the app, off the UI thread. The helper is the one
 * program that changes the system (helper/zbo-helper); the app only asks.
 * Read-only "status" runs the helper directly; everything else goes through
 * `sudo -n` and the package's sudoers rule, which allows exactly that one
 * binary. Nothing is passed through a shell, and the helper validates its own
 * arguments again.
 *
 * The power view model owns the one client. It submits a request under a tag
 * of its own choosing and asks for results from its timer, so nothing here
 * calls back into the UI. One worker thread runs the requests one at a time,
 * in the order they came: two helpers never change the system at once.
 *
 * A helper that hangs must not hang the app. A run is given up after two
 * minutes, or at once when the app closes. The helper is then asked to stop,
 * and the app waits two seconds at most for it to end.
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

// How one run of the helper ended. `tag` is the number the request was
// submitted under, so the caller can tell its requests apart.
struct HelperResult {
    int tag{0};
    int exit_code{-1};  // the helper's own, or -1: could not run, -2: given up
    std::string output; // stdout and stderr as one text, cut at 16 KiB
};

class HelperClient {
public:
    HelperClient();
    ~HelperClient();

    HelperClient(const HelperClient&) = delete;
    HelperClient& operator=(const HelperClient&) = delete;

    // Queues `zbo-helper <args...>`; results come back in order through poll().
    // `privileged` asks for the run through sudo, which a change needs.
    void submit(int tag, std::vector<std::string> args, bool privileged);
    // Hands over the oldest finished result, if there is one. Never waits.
    bool poll(HelperResult& result);
    // True from submit() until the caller has taken the result through poll().
    bool busy() const { return pending_.load() > 0; }

private:
    struct Request {
        int tag;
        std::vector<std::string> args;
        bool privileged;
    };

    // The worker thread: takes one request after another and runs it.
    void worker_loop();
    HelperResult run(const Request& request);

    // Set once in the constructor. The desktop build runs a stand-in for the
    // helper (tools/mock-helper) and has no sudo rule to go through.
    std::string helper_path_;
    bool use_sudo_{true};
    // How long one run may take, in milliseconds. Two minutes on the device.
    // The desktop build takes another figure from ZBO_HELPER_TIMEOUT_MS, so
    // that the tests need not wait that long (tests/test_helper_client.cpp).
    int timeout_ms_;

    // Shared by the UI thread and the worker, under mutex_.
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Request> requests_;
    std::deque<HelperResult> results_;

    // Read without the lock: by busy(), and by the destructor to stop the
    // helper that is running.
    std::atomic<int> pending_{0};
    std::atomic<int> child_pid_{0};
    std::atomic<bool> abort_{false};

    // Helpers that were given up and had not ended yet. Worker thread only.
    std::vector<int> abandoned_;

    // Tells the worker to end. Under mutex_ like the queues above.
    bool stopping_{false};

    // Started by the constructor, joined by the destructor.
    std::thread worker_;
};

} // namespace platform

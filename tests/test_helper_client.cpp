// SPDX-FileCopyrightText: 2026 mselin
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Host-side checks for the HelperClient (src/platform/helper_client.h), the
// part of the app that starts the root helper and waits for it. CMake builds
// this file into one program and runs it as the test `helper_client`
// (make check-build).
//
// The helper is stood in for by a shell script in the temporary directory,
// which the desktop build runs in its place when ZBO_HELPER names it. Its
// first argument picks what it does: answer, hang, refuse to end. The two
// minutes a run may take on the device are cut to a fraction of a second with
// ZBO_HELPER_TIMEOUT_MS. Nothing here runs sudo or the real helper.
//
// The tests follow the header from top to bottom: a result, the order of
// results, a helper that cannot be started, the cap on the output, what the
// helper inherits, a run that is given up, and closing the app during a run.

#include "check.h"
#include "helper_client.h"

#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <string>
#include <sys/wait.h>
#include <thread>

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

// What the stand-in does for each first argument.
const char* kStandIn = "case \"$1\" in\n"
                       "answer) echo \"out $2\"; echo problem >&2; exit 3 ;;\n"
                       "flood) head -c 65536 /dev/zero | tr '\\0' x ;;\n"
                       "environment) env ;;\n"
                       "descriptor) if [ -e /proc/$$/fd/97 ]; then echo inherited; else echo closed; fi ;;\n"
                       "hang) echo before; : > \"$ZBO_TEST_DIR/started\"; exec sleep 30 ;;\n"
                       "stubborn) trap '' TERM; echo stubborn; sleep 4 ;;\n"
                       "*) echo ok ;;\n"
                       "esac\n";

// Writes the stand-in and points the client at it. `timeout_ms` is the time a
// run may take, for every client made after this call.
fs::path use_stand_in(const std::string& name, int timeout_ms) {
    const fs::path dir = check::fresh_directory(name);
    check::use_helper_script(dir, kStandIn, timeout_ms);
    return dir;
}

double seconds_since(Clock::time_point start) {
    return std::chrono::duration<double>(Clock::now() - start).count();
}

void pause_ms(int milliseconds) {
    std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
}

// Waits for the next result as the app does, by asking again and again. A
// result that does not come within 20 seconds is a failure of its own, with
// the exit code -99 that no run gives.
platform::HelperResult next_result(platform::HelperClient& client) {
    platform::HelperResult result;
    const auto start = Clock::now();
    while (!client.poll(result)) {
        if (seconds_since(start) > 20.0) {
            result.exit_code = -99;
            return result;
        }
        pause_ms(5);
    }
    return result;
}

platform::HelperResult run_one(platform::HelperClient& client, std::vector<std::string> args) {
    client.submit(7, std::move(args), true);
    return next_result(client);
}

// True when this process has no child left, running or waiting to be
// collected: every helper that was started has been reaped.
bool no_child_left() {
    return ::waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD;
}

void test_result() {
    const fs::path dir = use_stand_in("client-result", 10000);
    platform::HelperClient client;
    CHECK(!client.busy());
    platform::HelperResult none;
    CHECK(!client.poll(none));

    client.submit(42, {"answer", "a b"}, true);
    CHECK(client.busy()); // from submit() until the result is taken
    const auto result = next_result(client);
    CHECK(!client.busy());
    CHECK(result.tag == 42);
    CHECK(result.exit_code == 3);
    // stdout and stderr both, and an argument with a space in one piece.
    CHECK(result.output == "out a b\nproblem\n");
    CHECK(no_child_left());
    fs::remove_all(dir);
}

void test_results_in_order() {
    const fs::path dir = use_stand_in("client-order", 10000);
    platform::HelperClient client;
    for (int tag = 1; tag <= 4; ++tag) {
        client.submit(tag, {"answer", std::to_string(tag)}, tag % 2 == 0);
    }
    for (int tag = 1; tag <= 4; ++tag) {
        CHECK(client.busy());
        const auto result = next_result(client);
        CHECK(result.tag == tag);
        CHECK(result.output == "out " + std::to_string(tag) + "\nproblem\n");
    }
    CHECK(!client.busy());
    fs::remove_all(dir);
}

void test_helper_missing() {
    const fs::path dir = use_stand_in("client-missing", 10000);
    ::setenv("ZBO_HELPER", (dir / "no-such-helper").c_str(), 1);
    platform::HelperClient client;
    const auto result = run_one(client, {"status"});
    CHECK(result.exit_code == 127);
    CHECK(result.output.empty());
    CHECK(no_child_left());
    fs::remove_all(dir);
}

void test_output_is_cut() {
    const fs::path dir = use_stand_in("client-flood", 10000);
    platform::HelperClient client;
    const auto result = run_one(client, {"flood"});
    CHECK(result.exit_code == 0); // read to the end, so the helper is not stopped by a full pipe
    CHECK(result.output.size() == 16 * 1024);
    CHECK(result.output.find_first_not_of('x') == std::string::npos);
    fs::remove_all(dir);
}

// The helper gets a small environment of fixed values. The desktop build adds
// the ZBO_ variables, which is how the stand-in finds its directory.
void test_environment() {
    const fs::path dir = use_stand_in("client-env", 10000);
    ::setenv("SESSION_SECRET", "not-for-root", 1);
    ::setenv("LD_PRELOAD_FOR_TEST", "/tmp/evil.so", 1);
    platform::HelperClient client;
    const auto result = run_one(client, {"environment"});
    CHECK(result.exit_code == 0);
    const std::string text = "\n" + result.output;
    CHECK(text.find("\nPATH=/usr/sbin:/usr/bin:/sbin:/bin\n") != std::string::npos);
    CHECK(text.find("\nLANG=C\n") != std::string::npos);
    CHECK(text.find("\nLC_ALL=C\n") != std::string::npos);
    CHECK(text.find("\nZBO_TEST_DIR=" + dir.string() + "\n") != std::string::npos);
    CHECK(text.find("SESSION_SECRET") == std::string::npos);
    CHECK(text.find("LD_PRELOAD_FOR_TEST") == std::string::npos);
    CHECK(text.find("\nHOME=") == std::string::npos);
    ::unsetenv("SESSION_SECRET");
    ::unsetenv("LD_PRELOAD_FOR_TEST");
    fs::remove_all(dir);
}

// A file the app has open without O_CLOEXEC does not reach the helper.
void test_descriptors_stay_with_the_app() {
    const fs::path dir = use_stand_in("client-fd", 10000);
    const int opened = ::open("/dev/null", O_RDONLY);
    CHECK(opened >= 0);
    CHECK(::dup2(opened, 97) == 97); // dup2() leaves O_CLOEXEC off
    platform::HelperClient client;
    const auto result = run_one(client, {"descriptor"});
    CHECK(result.output == "closed\n");
    ::close(97);
    ::close(opened);
    fs::remove_all(dir);
}

// Runs the stand-in's case `name`, which takes longer than a run may. The run
// has to come back as given up (-2) with `output`, the text written before
// that, after at least `least` and less than `most` seconds. Returns when the
// run began.
Clock::time_point given_up(platform::HelperClient& client,
                           const std::string& name,
                           const std::string& output,
                           double least,
                           double most) {
    const auto start = Clock::now();
    const auto result = run_one(client, {name});
    const double taken = seconds_since(start);
    CHECK(result.exit_code == -2);
    CHECK(result.output == output);
    CHECK(taken >= least);
    CHECK(taken < most);
    return start;
}

// A helper that takes too long is given up: the result is -2 with what the
// helper had written so far, the helper is told to end, and the next run is
// an ordinary one.
void test_run_given_up() {
    const fs::path dir = use_stand_in("client-timeout", 300);
    platform::HelperClient client;
    // Not the 30 seconds the helper wanted.
    const auto start = given_up(client, "hang", "before\n", 0.3, 10.0);
    CHECK(no_child_left());
    CHECK(seconds_since(start) < 10.0);

    const auto result = run_one(client, {"again"});
    CHECK(result.exit_code == 0);
    CHECK(result.output == "ok\n");
    fs::remove_all(dir);
}

// A helper that does not end when told to (under sudo the signal may not even
// be allowed) holds the app up for two seconds and no longer. It is collected
// by a later run, once it has ended by itself.
void test_helper_that_will_not_end() {
    const fs::path dir = use_stand_in("client-stubborn", 300);
    platform::HelperClient client;
    // Given up before the helper's own four seconds were over.
    const auto start = given_up(client, "stubborn", "stubborn\n", 2.0, 3.5);
    CHECK(!no_child_left());

    auto result = run_one(client, {"again"});
    CHECK(result.exit_code == 0);
    while (seconds_since(start) < 4.5) {
        pause_ms(50);
    }
    result = run_one(client, {"again"}); // step 1 of a run collects the old helper
    CHECK(result.exit_code == 0);
    CHECK(no_child_left());
    fs::remove_all(dir);
}

// Closing the app does not wait for a run to end: the helper is told to end,
// requests that had not started are dropped, and the destructor returns.
void test_closing_during_a_run() {
    const fs::path dir = use_stand_in("client-close", 60000);
    const auto start = Clock::now();
    {
        platform::HelperClient client;
        client.submit(1, {"hang"}, true);
        client.submit(2, {"hang"}, true);
        while (!fs::exists(dir / "started") && seconds_since(start) < 10.0) {
            pause_ms(5);
        }
        CHECK(fs::exists(dir / "started"));
        fs::remove(dir / "started");
    }
    CHECK(seconds_since(start) < 15.0);
    CHECK(no_child_left());
    CHECK(!fs::exists(dir / "started")); // the second request never ran
    fs::remove_all(dir);
}

} // namespace

int main() {
    void (*const tests[])() = {test_result,
                               test_results_in_order,
                               test_helper_missing,
                               test_output_is_cut,
                               test_environment,
                               test_descriptors_stay_with_the_app,
                               test_run_given_up,
                               test_helper_that_will_not_end,
                               test_closing_during_a_run};
    for (const auto test : tests) {
        test();
    }
    return check::finish("helper_client");
}

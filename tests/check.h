// SPDX-FileCopyrightText: 2026 mselin
// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the C++ test programs share: the CHECK macro, the way a program ends,
// and a directory of made-up files.
//
// A check that fails is reported with its file and line and the run goes on,
// so one run shows every failure. A test program calls its tests from main()
// and returns finish("<its name>").

#pragma once

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace check {

inline int failures = 0;

#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition);               \
            ++check::failures;                                                                               \
        }                                                                                                    \
    } while (false)

// The exit status of a test program, with a line that says how the run went.
inline int finish(const char* name) {
    if (failures) {
        std::fprintf(stderr, "%s: %d check(s) failed\n", name, failures);
        return EXIT_FAILURE;
    }
    std::printf("%s: all checks passed\n", name);
    return EXIT_SUCCESS;
}

// A new, empty directory under the temporary directory, named after the test
// and this process so that two runs at once do not share it.
inline std::filesystem::path fresh_directory(const std::string& name) {
    const auto dir =
        std::filesystem::temp_directory_path() / ("zbo-" + name + "-" + std::to_string(::getpid()));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

inline std::string slurp(const std::filesystem::path& path) {
    std::ifstream file(path);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// Writes a file, and the directories above it when they are not there yet.
inline void write_file(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::trunc) << content;
}

// A program for the app to run in place of the root helper: a shell script.
inline void write_script(const std::filesystem::path& path, const std::string& body) {
    write_file(path, "#!/bin/sh\n" + body);
    ::chmod(path.c_str(), 0755);
}

// Writes `body` as the stand-in for the root helper in `dir` and points the
// app at it: ZBO_HELPER, the time one run may take (ZBO_HELPER_TIMEOUT_MS),
// and ZBO_TEST_DIR, by which the script finds its own files. All three hold
// for every HelperClient made after this call.
inline void use_helper_script(const std::filesystem::path& dir, const std::string& body, int timeout_ms) {
    write_script(dir / "helper", body);
    ::setenv("ZBO_HELPER", (dir / "helper").c_str(), 1);
    ::setenv("ZBO_HELPER_TIMEOUT_MS", std::to_string(timeout_ms).c_str(), 1);
    ::setenv("ZBO_TEST_DIR", dir.c_str(), 1);
}

} // namespace check

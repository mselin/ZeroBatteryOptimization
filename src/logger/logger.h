/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// The app's log: one line per message on standard output, saying how serious it is and where it came from.
//
// A caller writes LOG_INFO("read {} lines", n), with a format string of the fmt library, and the line is
//
//     [zbo][I][app.cpp:120] read 3 lines
//
// The first bracket is the tag, which src/app/app.cpp sets once at start. The letter is the level. The last
// bracket is the file and line of the LOG_ call. A timestamp can be switched on, and comes between the level
// and the place. On a terminal that shows colours, the line is coloured by its level.
//
// A message passes two filters. At compile time, APP_LOG_LEVEL decides which LOG_ macros produce code at
// all: a macro below it expands to nothing, and its arguments are not evaluated. At run time,
// Logger::set_level() decides which of the remaining messages are printed. With neither set, everything is
// compiled in and INFO and above are printed.
//
// Read in this order: the compile-time levels, the two enums, the Logger class (the settings first, then one
// function for each level, without and with a place), and at the end of the file the LOG_ macros, which are
// what the rest of the app calls.
//
// Left out: log files and threads. A line goes to standard output through printf, and the settings are plain
// static variables with no lock.
//
// This module comes from the CardputerZero app template, and its code is the template's.

#pragma once

#include <fmt/format.h>
#include <string>
#include <utility>

// Compile-time log filtering. Larger values keep more verbose logs.
// Example: -DAPP_LOG_LEVEL=APP_LOG_LEVEL_DEBUG keeps DEBUG and above.
#define APP_LOG_LEVEL_OFF   0
#define APP_LOG_LEVEL_FATAL 1
#define APP_LOG_LEVEL_ERROR 2
#define APP_LOG_LEVEL_WARN  3
#define APP_LOG_LEVEL_INFO  4
#define APP_LOG_LEVEL_DEBUG 5
#define APP_LOG_LEVEL_TRACE 6

#ifndef APP_LOG_LEVEL
#define APP_LOG_LEVEL APP_LOG_LEVEL_TRACE
#endif

#if APP_LOG_LEVEL < APP_LOG_LEVEL_OFF || APP_LOG_LEVEL > APP_LOG_LEVEL_TRACE
#error "APP_LOG_LEVEL must be one of APP_LOG_LEVEL_OFF/FATAL/ERROR/WARN/INFO/DEBUG/TRACE"
#endif

namespace logger {

// The run-time levels, from the most detail to none, so that "at least this serious" is a comparison. The
// compile-time numbers above run the other way: there a larger number keeps more.
enum class LogLevel {
    TRACE = 0,
    DEBUG,
    INFO,
    WARN,
    ERROR,
    FATAL,
    OFF
};

// Whether a line is coloured. AUTO colours it when the NO_COLOR variable is not set, standard output is a
// terminal, and TERM names a kind of terminal known to show colours.
enum class ColorMode {
    AUTO,
    ENABLE,
    DISABLE
};

// Everything is static: there is one log for the process, and nothing to construct or pass around.
class Logger {
public:
    // The settings. They can be changed at any time and apply from the next message on. init() does nothing
    // today; the app calls it first, so that set-up has a place if it is ever needed.
    static void init();

    static void set_level(LogLevel level);
    static LogLevel level();

    static void set_tag(const char* tag);
    static const char* tag();

    static void set_color_mode(ColorMode mode);

    static void set_timestamp_enabled(bool enabled);
    static bool timestamp_enabled();

    // What the compile-time filter keeps, for code that wants to skip preparing a costly message that would
    // not be compiled in anyway.
    static constexpr int compile_level() { return APP_LOG_LEVEL; }
    static constexpr bool should_compile_trace() { return APP_LOG_LEVEL >= APP_LOG_LEVEL_TRACE; }
    static constexpr bool should_compile_debug() { return APP_LOG_LEVEL >= APP_LOG_LEVEL_DEBUG; }
    static constexpr bool should_compile_info() { return APP_LOG_LEVEL >= APP_LOG_LEVEL_INFO; }
    static constexpr bool should_compile_warn() { return APP_LOG_LEVEL >= APP_LOG_LEVEL_WARN; }
    static constexpr bool should_compile_error() { return APP_LOG_LEVEL >= APP_LOG_LEVEL_ERROR; }
    static constexpr bool should_compile_fatal() { return APP_LOG_LEVEL >= APP_LOG_LEVEL_FATAL; }

    // One function for each level. These print no place; the LOG_ macros do not use them. fmt checks the
    // format string against the arguments at compile time.
    template<typename... Args>
    static void trace(fmt::format_string<Args...> fmt_str,
                      Args&&... args)
    {
        log(LogLevel::TRACE,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...));
    }

    template<typename... Args>
    static void debug(fmt::format_string<Args...> fmt_str,
                      Args&&... args)
    {
        log(LogLevel::DEBUG,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...));
    }

    template<typename... Args>
    static void info(fmt::format_string<Args...> fmt_str,
                     Args&&... args)
    {
        log(LogLevel::INFO,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...));
    }

    template<typename... Args>
    static void warn(fmt::format_string<Args...> fmt_str,
                     Args&&... args)
    {
        log(LogLevel::WARN,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...));
    }

    template<typename... Args>
    static void error(fmt::format_string<Args...> fmt_str,
                      Args&&... args)
    {
        log(LogLevel::ERROR,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...));
    }

    template<typename... Args>
    static void fatal(fmt::format_string<Args...> fmt_str,
                      Args&&... args)
    {
        log(LogLevel::FATAL,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...));
    }

    // The same with the place the message came from. The LOG_ macros call these with __FILE__ and __LINE__.
    template<typename... Args>
    static void trace_at(const char* file,
                         int line,
                         fmt::format_string<Args...> fmt_str,
                         Args&&... args)
    {
        log(LogLevel::TRACE,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...),
            file,
            line);
    }

    template<typename... Args>
    static void debug_at(const char* file,
                         int line,
                         fmt::format_string<Args...> fmt_str,
                         Args&&... args)
    {
        log(LogLevel::DEBUG,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...),
            file,
            line);
    }

    template<typename... Args>
    static void info_at(const char* file,
                        int line,
                        fmt::format_string<Args...> fmt_str,
                        Args&&... args)
    {
        log(LogLevel::INFO,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...),
            file,
            line);
    }

    template<typename... Args>
    static void warn_at(const char* file,
                        int line,
                        fmt::format_string<Args...> fmt_str,
                        Args&&... args)
    {
        log(LogLevel::WARN,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...),
            file,
            line);
    }

    template<typename... Args>
    static void error_at(const char* file,
                         int line,
                         fmt::format_string<Args...> fmt_str,
                         Args&&... args)
    {
        log(LogLevel::ERROR,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...),
            file,
            line);
    }

    template<typename... Args>
    static void fatal_at(const char* file,
                         int line,
                         fmt::format_string<Args...> fmt_str,
                         Args&&... args)
    {
        log(LogLevel::FATAL,
            fmt::format(fmt_str,
                        std::forward<Args>(args)...),
            file,
            line);
    }

private:
    // The one place where a line is put together and printed, after the two questions below it: is this
    // level printed now, and is the line coloured.
    static void log(LogLevel level,
                    const std::string& msg,
                    const char* file = nullptr,
                    int line = 0);

    static bool should_log(LogLevel level);

    static bool should_use_color();

private:
    // The settings before anything sets them: INFO and above, no tag, colour decided by AUTO, no timestamp.
    inline static LogLevel level_ = LogLevel::INFO;
    inline static std::string tag_ = "";
    inline static ColorMode color_mode_ = ColorMode::AUTO;
    inline static bool timestamp_enabled_ = false;
};

} // namespace logger

// What the rest of the app calls. A macro, so that __FILE__ and __LINE__ are those of the caller, and so that
// a level below APP_LOG_LEVEL leaves no code behind.
#if APP_LOG_LEVEL >= APP_LOG_LEVEL_TRACE
#define LOG_TRACE(...) ::logger::Logger::trace_at(__FILE__, __LINE__, __VA_ARGS__)
#else
#define LOG_TRACE(...) do {} while (0)
#endif

#if APP_LOG_LEVEL >= APP_LOG_LEVEL_DEBUG
#define LOG_DEBUG(...) ::logger::Logger::debug_at(__FILE__, __LINE__, __VA_ARGS__)
#else
#define LOG_DEBUG(...) do {} while (0)
#endif

#if APP_LOG_LEVEL >= APP_LOG_LEVEL_INFO
#define LOG_INFO(...) ::logger::Logger::info_at(__FILE__, __LINE__, __VA_ARGS__)
#else
#define LOG_INFO(...) do {} while (0)
#endif

#if APP_LOG_LEVEL >= APP_LOG_LEVEL_WARN
#define LOG_WARN(...) ::logger::Logger::warn_at(__FILE__, __LINE__, __VA_ARGS__)
#else
#define LOG_WARN(...) do {} while (0)
#endif

#if APP_LOG_LEVEL >= APP_LOG_LEVEL_ERROR
#define LOG_ERROR(...) ::logger::Logger::error_at(__FILE__, __LINE__, __VA_ARGS__)
#else
#define LOG_ERROR(...) do {} while (0)
#endif

#if APP_LOG_LEVEL >= APP_LOG_LEVEL_FATAL
#define LOG_FATAL(...) ::logger::Logger::fatal_at(__FILE__, __LINE__, __VA_ARGS__)
#else
#define LOG_FATAL(...) do {} while (0)
#endif

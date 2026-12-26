/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
 
#include "logger.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#ifdef _WIN32
#  include <io.h>
#  include <process.h>
#else
#  include <unistd.h>
#endif


#ifdef _WIN32
#  ifndef STDOUT_FILENO
#    define STDOUT_FILENO 1
#  endif

#  ifndef isatty
#    define isatty _isatty
#  endif
#endif

namespace logger {

// A line is a prefix of bracketed fields, a space, and the message. This file reads from the settings to the
// two questions asked of every message, and then down to log(), which asks them and prints the line.

// ANSI escape codes: a colour for each level, and RESET to end the colour at the end of the line.
constexpr const char* RESET   = "\033[0m";
constexpr const char* GRAY    = "\033[90m";
constexpr const char* CYAN    = "\033[36m";
constexpr const char* GREEN   = "\033[32m";
constexpr const char* YELLOW  = "\033[33m";
constexpr const char* RED     = "\033[31m";
constexpr const char* MAGENTA = "\033[35m";

// The settings. Each is one static variable, declared with its default in the header.

void Logger::init() {
}

void Logger::set_level(LogLevel level) {
    level_ = level;
}

LogLevel Logger::level() {
    return level_;
}

void Logger::set_tag(const char* tag) {
    tag_ = tag ? tag : "";
}

const char* Logger::tag() {
    return tag_.c_str();
}

void Logger::set_color_mode(ColorMode mode) {
    color_mode_ = mode;
}

void Logger::set_timestamp_enabled(bool enabled) {
    timestamp_enabled_ = enabled;
}

bool Logger::timestamp_enabled() {
    return timestamp_enabled_;
}

// A message is printed when it is at least as serious as the level that is set. OFF is the top of that
// order, and the second test keeps it meaning "nothing" whatever level a message has.
bool Logger::should_log(LogLevel level) {
    return level >= level_ && level_ != LogLevel::OFF;
}

// Nothing is asked of the terminal itself: TERM is searched for the names of the terminal families that
// show colours.
bool term_supports_color() {
    const char* term = getenv("TERM");
    if (!term)
        return false;

    return strstr(term, "xterm") || strstr(term, "color") || strstr(term, "ansi") || strstr(term, "screen") ||
           strstr(term, "tmux") || strstr(term, "rxvt");
}

// A setting of ENABLE or DISABLE decides by itself. AUTO asks the surroundings, and the first "no" wins.
bool Logger::should_use_color() {
    switch (color_mode_) {
    case ColorMode::DISABLE:
        return false;
    case ColorMode::ENABLE:
        return true;
    case ColorMode::AUTO:
    default:
        break;
    }

    if (getenv("NO_COLOR"))
        return false;
    // Escape codes in a file or a pipe would only be noise, so colour needs a terminal.
    if (isatty(STDOUT_FILENO) == 0)
        return false;
    return term_supports_color();
}

// Printing a line. What log() needs comes first: how a level looks, then the parts of the prefix.

const char* level_to_color(LogLevel level) {
    switch (level){
        case LogLevel::TRACE: return GRAY;
        case LogLevel::DEBUG: return CYAN;
        case LogLevel::INFO : return GREEN;
        case LogLevel::WARN : return YELLOW;
        case LogLevel::ERROR: return RED;
        case LogLevel::FATAL: return MAGENTA;
        default             : return RESET;
    }
}

const char* level_to_string(LogLevel level) {
    switch (level) {
        case LogLevel::TRACE: return "T";
        case LogLevel::DEBUG: return "D";
        case LogLevel::INFO : return "I";
        case LogLevel::WARN : return "W";
        case LogLevel::ERROR: return "E";
        case LogLevel::FATAL: return "F";
        default             : return "?";
    }
}

// __FILE__ is the path the compiler was given, and only the file name goes into the line. Both separators
// are looked for, because a path from a Windows build has backslashes. No path gives no name.
const char* base_name(const char* path) {
    if (!path || path[0] == '\0') {
        return nullptr;
    }

    const char* slash = strrchr(path, '/');
    const char* backslash = strrchr(path, '\\');
    const char* sep = slash;
    if (backslash && (!sep || backslash > sep)) {
        sep = backslash;
    }
    return sep ? sep + 1 : path;
}

// Local time to the second, as year-month-day hour:minute:second. Month and day are not padded with a zero.
std::string current_timestamp() {
    std::time_t now = std::time(nullptr);
    std::tm tm_now{};
#ifdef _WIN32
    localtime_s(&tm_now, &now);
#else
    localtime_r(&now, &tm_now);
#endif


    char buffer[32];
    std::snprintf(buffer,
                  sizeof(buffer),
                  "%d-%d-%d %02d:%02d:%02d",
                  tm_now.tm_year + 1900,
                  tm_now.tm_mon + 1,
                  tm_now.tm_mday,
                  tm_now.tm_hour,
                  tm_now.tm_min,
                  tm_now.tm_sec);
    return buffer;
}

// The fields in their fixed order: tag, level, timestamp, place. A field with nothing to say is left out,
// and the place needs both a file name and a line above zero.
std::string make_prefix(LogLevel level,
                        const std::string& tag,
                        bool timestamp_enabled,
                        const char* file,
                        int line) {
    std::string prefix;
    if (!tag.empty()) {
        prefix += fmt::format("[{}]", tag);
    }

    prefix += fmt::format("[{}]", level_to_string(level));

    if (timestamp_enabled) {
        prefix += fmt::format("[{}]", current_timestamp());
    }

    const char* name = base_name(file);
    if (name && line > 0) {
        prefix += fmt::format("[{}:{}]", name, line);
    }

    return prefix;
}

void Logger::log(LogLevel level,
                 const std::string& msg,
                 const char* file,
                 int line) {
    if (!should_log(level)) return;

    std::string prefix = make_prefix(level, tag_, timestamp_enabled_, file, line);
    
    if (should_use_color()) {
        printf("%s%s %s%s\n",
               level_to_color(level),
               prefix.c_str(),
               msg.c_str(),
               RESET);
    } else {
        printf("%s %s\n",
               prefix.c_str(),
               msg.c_str());
    }
}

} // namespace logger

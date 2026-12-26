/*
 * SPDX-FileCopyrightText: 2026 mselin
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Replacing a small settings file so that a power cut cannot leave it half
 * written. The device runs from a battery and is switched off without
 * warning, and the files the app keeps (its configuration, the custom sets)
 * are read again at the next start.
 *
 * One function, in the header. It is for whole files of a few lines: nothing
 * here appends, locks or keeps a backup copy.
 */

#pragma once

#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace model {

// Replaces the file at `path` with `text` so that a power cut leaves either
// the old content or the new one, never a truncated file: the text goes to a
// temporary file next to it, is flushed to the medium, and is then renamed
// over the target. An existing file keeps its permission bits. On failure the
// target is untouched, the temporary file is removed and errno says why.
inline bool write_file_atomic(const std::string& path, const std::string& text) {
    mode_t mode = 0644;
    struct stat existing{};
    if (::stat(path.c_str(), &existing) == 0) {
        mode = existing.st_mode & 0777;
    }

    const std::string temporary = path + ".tmp";
    const int descriptor =
        ::open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, mode);
    if (descriptor < 0) {
        return false;
    }

    bool ok = ::fchmod(descriptor, mode) == 0;
    std::size_t written = 0;
    while (ok && written < text.size()) {
        const ssize_t count = ::write(descriptor, text.data() + written, text.size() - written);
        if (count < 0 && errno == EINTR) {
            continue;
        }
        if (count <= 0) {
            ok = false;
        }
        else {
            written += static_cast<std::size_t>(count);
        }
    }
    ok = ok && ::fsync(descriptor) == 0;
    ok = (::close(descriptor) == 0) && ok;
    ok = ok && ::rename(temporary.c_str(), path.c_str()) == 0;
    if (!ok) {
        const int reason = errno;
        ::unlink(temporary.c_str());
        errno = reason; // for the caller's message
        return false;
    }

    // Make the rename itself durable. Not fatal if the directory cannot be
    // opened: the file is complete either way.
    const auto slash = path.find_last_of('/');
    const std::string directory = slash == std::string::npos ? "." : path.substr(0, slash + 1);
    const int directory_fd = ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory_fd >= 0) {
        ::fsync(directory_fd);
        ::close(directory_fd);
    }
    return true;
}

} // namespace model

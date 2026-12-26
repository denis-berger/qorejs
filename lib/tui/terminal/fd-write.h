#pragma once

#include <cerrno>
#include <cstddef>

#include <poll.h>
#include <unistd.h>

namespace tui {

// Writes all of it. One write() is not enough: a signal ends it in the middle of a
// frame, and a terminal that another program left non-blocking takes what fits. The
// rest would be missing on the screen until it changes the next time.
//
// Waits at most `timeoutMs` at a time for room, -1 for as long as it takes. False: the
// terminal is gone, or gave no room. Safe in a signal handler.
inline bool writeAll(int fd, const char* data, size_t size, int timeoutMs = -1) noexcept
{
    while (size > 0) {
        const ssize_t n = ::write(fd, data, size);
        if (n > 0) {
            data += n;
            size -= size_t(n);
        } else if (n < 0 && errno == EAGAIN) {
            pollfd p{fd, POLLOUT, 0};
            const int ready = ::poll(&p, 1, timeoutMs);
            if (ready == 0 || (ready < 0 && errno != EINTR))
                return false;
        } else if (n == 0 || errno != EINTR) {
            return false;
        }
    }
    return true;
}

} // namespace tui

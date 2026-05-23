#include "raw_mode.h"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <initializer_list>
#include <termios.h>
#include <unistd.h>

namespace {

// Enter alt screen, hide cursor. Restore: show cursor, leave alt screen.
constexpr char     kEnterSeq[]   = "\x1b[?1049h\x1b[?25l";
constexpr unsigned kEnterLen     = sizeof(kEnterSeq) - 1;
constexpr char     kRestoreSeq[] = "\x1b[?25h\x1b[?1049l";
constexpr unsigned kRestoreLen   = sizeof(kRestoreSeq) - 1;

// TU-private state for the restore path. Stashed here (not on the RawMode
// instance) so the atexit / signal handlers can reach it without chasing
// pointers through possibly-already-destroyed objects.
struct termios g_origTermios{};
bool           g_termiosSaved = false;
// false = restore needs to run; true = already restored / nothing to do.
std::atomic<bool> g_restored{true};
bool g_hooksInstalled = false;

void doRestore() noexcept {
    bool expected = false;
    if (!g_restored.compare_exchange_strong(expected, true)) return;
    if (g_termiosSaved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
    }
    // ::write of a constant byte sequence is async-signal-safe; intentionally
    // avoid Qt streams / iostreams during shutdown.
    ssize_t r = ::write(STDOUT_FILENO, kRestoreSeq, kRestoreLen);
    (void)r;
}

void signalRestoreHandler(int sig) noexcept {
    doRestore();
    // Re-raise with the default handler so the kernel produces the right
    // exit code / core dump.
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

void atexitHandler() noexcept { doRestore(); }

void installHooksOnce() {
    if (g_hooksInstalled) return;
    g_hooksInstalled = true;
    std::atexit(atexitHandler);
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL}) {
        std::signal(s, signalRestoreHandler);
    }
}

} // namespace

RawMode::RawMode() {
    installHooksOnce();
    if (tcgetattr(STDIN_FILENO, &m_orig) == 0) {
        m_termiosSaved = true;
        g_origTermios  = m_orig;
        g_termiosSaved = true;
        struct termios raw = m_orig;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
    ssize_t r = ::write(STDOUT_FILENO, kEnterSeq, kEnterLen);
    (void)r;
    g_restored.store(false);
    m_active = true;
}

RawMode::~RawMode() {
    if (m_active) doRestore();
}

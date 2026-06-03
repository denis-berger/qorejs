#include "raw_mode.h"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <initializer_list>
#include <termios.h>
#include <unistd.h>

namespace {

// Alt-screen mode: enter alt screen + hide cursor.  Restore resets the
// DECSCUSR cursor shape to the terminal default (ESC[0 q) before showing it,
// so a crash/exit mid-edit doesn't leave a bar/block cursor in the shell.
constexpr char     kEnterAlt[]      = "\x1b[?1049h\x1b[?25l";
constexpr unsigned kEnterAltLen     = sizeof(kEnterAlt) - 1;
constexpr char     kRestoreAlt[]    = "\x1b[0 q\x1b[?25h\x1b[?1049l";
constexpr unsigned kRestoreAltLen   = sizeof(kRestoreAlt) - 1;

// Inline mode: hide/show cursor only (no alt-screen switch).
constexpr char     kEnterInline[]      = "\x1b[?25l";
constexpr unsigned kEnterInlineLen     = sizeof(kEnterInline) - 1;
constexpr char     kRestoreInline[]    = "\x1b[0 q\x1b[?25h";
constexpr unsigned kRestoreInlineLen   = sizeof(kRestoreInline) - 1;

bool g_altScreen = true;

// SGR extended mouse tracking enable/disable sequences (?1002 button+drag,
// ?1006 SGR coordinates). Disabled in the restore path when active.
constexpr char     kDisableMouse[]    = "\x1b[?1006l\x1b[?1002l";
constexpr unsigned kDisableMouseLen   = sizeof(kDisableMouse) - 1;
bool               g_mouseTracking     = false;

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
    if (g_mouseTracking) {
        ssize_t m = ::write(STDOUT_FILENO, kDisableMouse, kDisableMouseLen);
        (void)m;
    }
    if (g_termiosSaved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
    }
    const char*    seq = g_altScreen ? kRestoreAlt    : kRestoreInline;
    const unsigned len = g_altScreen ? kRestoreAltLen : kRestoreInlineLen;
    ssize_t r = ::write(STDOUT_FILENO, seq, len);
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
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL,
                  SIGHUP, SIGTERM, SIGINT}) {
        std::signal(s, signalRestoreHandler);
    }
}

} // namespace

RawMode::RawMode(bool altScreen) {
    installHooksOnce();
    g_altScreen = altScreen;
    if (tcgetattr(STDIN_FILENO, &m_orig) == 0) {
        m_termiosSaved = true;
        g_origTermios  = m_orig;
        g_termiosSaved = true;
        struct termios raw = m_orig;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
    }
    const char*    seq = altScreen ? kEnterAlt    : kEnterInline;
    const unsigned len = altScreen ? kEnterAltLen : kEnterInlineLen;
    ssize_t r = ::write(STDOUT_FILENO, seq, len);
    (void)r;
    g_restored.store(false);
    m_active = true;
}

RawMode::~RawMode() {
    if (m_active) doRestore();
}

void setMouseTracking(bool enabled) {
    g_mouseTracking = enabled;
}

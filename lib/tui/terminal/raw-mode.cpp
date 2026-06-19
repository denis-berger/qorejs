#include "raw-mode.h"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <initializer_list>
#include <termios.h>
#include <unistd.h>

// -----------------------------------------------------------------------------

// Alt-screen mode: enter alt screen + hide cursor.  Restore resets the
// DECSCUSR cursor shape to the terminal default (ESC[0 q) before showing it,
// so a crash/exit mid-edit doesn't leave a bar/block cursor in the shell.
static constexpr char     kEnterAlt[]      = "\x1b[?1049h\x1b[?25l";
static constexpr unsigned kEnterAltLen     = sizeof(kEnterAlt) - 1;
static constexpr char     kRestoreAlt[]    = "\x1b[0 q\x1b[?25h\x1b[?1049l";
static constexpr unsigned kRestoreAltLen   = sizeof(kRestoreAlt) - 1;

// Inline mode: hide/show cursor only (no alt-screen switch).
static constexpr char     kEnterInline[]      = "\x1b[?25l";
static constexpr unsigned kEnterInlineLen     = sizeof(kEnterInline) - 1;
static constexpr char     kRestoreInline[]    = "\x1b[0 q\x1b[?25h";
static constexpr unsigned kRestoreInlineLen   = sizeof(kRestoreInline) - 1;

static bool g_altScreen = true;

// SGR extended mouse tracking enable/disable sequences (?1002 button+drag,
// ?1006 SGR coordinates). Disabled in the restore path when active.
static constexpr char     kDisableMouse[]    = "\x1b[?1006l\x1b[?1002l";
static constexpr unsigned kDisableMouseLen   = sizeof(kDisableMouse) - 1;
static bool               g_mouseTracking     = false;

// TU-private state for the restore path. Stashed here (not on the RawMode
// instance) so the atexit / signal handlers can reach it without chasing
// pointers through possibly-already-destroyed objects.
static struct termios g_origTermios{};
static bool           g_termiosSaved = false;
// false = restore needs to run; true = already restored / nothing to do.
static std::atomic<bool> g_restored{true};
static bool g_hooksInstalled = false;

// -----------------------------------------------------------------------------

static void doRestore() noexcept
{
    bool expected = false;
    if (!g_restored.compare_exchange_strong(expected, true))
        return;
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

// -----------------------------------------------------------------------------

static void signalRestoreHandler(int sig) noexcept
{
    doRestore();
    // Re-raise with the default handler so the kernel produces the right
    // exit code / core dump.
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

// -----------------------------------------------------------------------------

static void atexitHandler() noexcept
{
    doRestore();
}

// -----------------------------------------------------------------------------

static void installHooksOnce()
{
    if (g_hooksInstalled)
        return;
    g_hooksInstalled = true;
    std::atexit(atexitHandler);
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL,
                  SIGHUP, SIGTERM, SIGINT}) {
        std::signal(s, signalRestoreHandler);
    }
}

// -----------------------------------------------------------------------------

RawMode::RawMode(bool altScreen)
{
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

// -----------------------------------------------------------------------------

RawMode::~RawMode()
{
    if (m_active)
        doRestore();
}

// -----------------------------------------------------------------------------

void setMouseTracking(bool enabled)
{
    g_mouseTracking = enabled;
}

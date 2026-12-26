#include "raw-mode.h"

#include "tui/terminal/fd-write.h"
#include "tui/terminal/restore-sequences.h"

#include <atomic>
#include <csignal>
#include <cstdlib>
#include <initializer_list>
#include <termios.h>
#include <unistd.h>

// Enter/restore/mouse-disable bytes live in tui:: (restore-sequences.h), shared
// with the tty-agnostic restore-seq seam (§5.3) so the local signal path and
// TuiTerminal::pushRestore emit identical bytes. Brought in unqualified so the
// existing signal-path references read unchanged.
using tui::kDisableMouse;
using tui::kEnterAlt;
using tui::kEnterInline;
using tui::kRestoreAlt;
using tui::kRestoreInline;

static constexpr unsigned kEnterAltLen      = sizeof(kEnterAlt) - 1;
static constexpr unsigned kRestoreAltLen    = sizeof(kRestoreAlt) - 1;
static constexpr unsigned kEnterInlineLen   = sizeof(kEnterInline) - 1;
static constexpr unsigned kRestoreInlineLen = sizeof(kRestoreInline) - 1;
static constexpr unsigned kDisableMouseLen  = sizeof(kDisableMouse) - 1;

static bool g_altScreen    = true;
static bool g_mouseTracking = false;

// TU-private state for the restore path. Stashed here (not on the RawMode
// instance) so the atexit / signal handlers can reach it without chasing
// pointers through possibly-already-destroyed objects.
static struct termios g_origTermios{};
static bool           g_termiosSaved = false;
// false = restore needs to run; true = already restored / nothing to do.
static std::atomic<bool> g_restored{true};

// How long the restore waits for room in a terminal that takes nothing, in ms.
static constexpr int kRestoreTimeout = 200;

// -----------------------------------------------------------------------------

static void doRestore() noexcept
{
    bool expected = false;
    if (!g_restored.compare_exchange_strong(expected, true))
        return;
    if (g_mouseTracking)
        tui::writeAll(STDOUT_FILENO, kDisableMouse, kDisableMouseLen, kRestoreTimeout);
    if (g_termiosSaved) {
        tcsetattr(STDIN_FILENO, TCSANOW, &g_origTermios);
    }
    const char*    seq = g_altScreen ? kRestoreAlt    : kRestoreInline;
    const unsigned len = g_altScreen ? kRestoreAltLen : kRestoreInlineLen;
    tui::writeAll(STDOUT_FILENO, seq, len, kRestoreTimeout);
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

static void installHooks()
{
    static const bool atexitDone = (std::atexit(atexitHandler), true);
    (void)atexitDone;

    // Only signals that would end the process unseen. One that the script handles
    // (onSignal) or that is ignored (SIGHUP under nohup) stays as it is.
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL,
                  SIGHUP, SIGTERM, SIGINT}) {
        struct sigaction now{};
        if (::sigaction(s, nullptr, &now) == 0 && !(now.sa_flags & SA_SIGINFO)
            && now.sa_handler == SIG_DFL)
            std::signal(s, signalRestoreHandler);
    }
}

// -----------------------------------------------------------------------------

RawMode::RawMode(bool altScreen)
{
    installHooks();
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
    tui::writeAll(STDOUT_FILENO, seq, len);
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

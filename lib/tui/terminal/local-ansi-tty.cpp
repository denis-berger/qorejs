#include "tui/terminal/local-ansi-tty.h"
#include "tui/terminal/fd-write.h"
#include "tui/terminal/raw-mode.h"

#include <cerrno>
#include <csignal>

#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

// -----------------------------------------------------------------------------

int LocalTtyAnsiTty::s_sigwinchPipe[2] = { -1, -1 };

// -----------------------------------------------------------------------------

LocalTtyAnsiTty::LocalTtyAnsiTty(QObject* parent)
    : TuiAnsiTty(parent) {}

// -----------------------------------------------------------------------------

LocalTtyAnsiTty::~LocalTtyAnsiTty()
{
    stop();
}

// -----------------------------------------------------------------------------

bool LocalTtyAnsiTty::write(const QByteArray& ansi)
{
    // Straight to fd 1. LocalTtyAnsiTty is interactive-only (the TuiScreenBase
    // ctor selects HeadlessTty for the piped path), so this is only reached on a
    // real terminal.
    return tui::writeAll(STDOUT_FILENO, ansi.constData(), size_t(ansi.size()));
}

// -----------------------------------------------------------------------------

QSize LocalTtyAnsiTty::size() const
{
    // Fresh ioctl every call (never cached): doRender re-reads each frame, and
    // a resize (SIGWINCH) only changes what the next ioctl returns.
    struct winsize ws;
    int cols = 80, rows = 24;
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
        if (ws.ws_col > 0) cols = ws.ws_col;
        if (ws.ws_row > 0) rows = ws.ws_row;
    }
    return QSize(cols, rows);
}

// -----------------------------------------------------------------------------

bool LocalTtyAnsiTty::isInteractive() const
{
    return ::isatty(STDOUT_FILENO);
}

// -----------------------------------------------------------------------------

tui::ColorTier LocalTtyAnsiTty::colorTier() const
{
    return tui::detectColorTier();
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::start()
{
    if (m_started)
        return;

    // RawMode (RAII): enter raw termios + alt-screen, install the idempotent
    // atexit/signal restore hooks. Raw mode first, then input, then SIGWINCH.
    m_rawMode = std::make_unique<RawMode>(m_altScreen);

    // stdin: raw keystroke bytes → dataReceived.
    m_stdinNotifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_stdinNotifier, &QSocketNotifier::activated,
            this, [this] { onStdinReady(); });

    // SIGWINCH (resize): self-pipe trick → sizeChanged. The handler runs in
    // async-signal context and only writes one byte to the pipe.
    if (::pipe2(s_sigwinchPipe, O_CLOEXEC | O_NONBLOCK) == 0) {
        m_sigwinchNotifier = new QSocketNotifier(s_sigwinchPipe[0],
                                                  QSocketNotifier::Read, this);
        connect(m_sigwinchNotifier, &QSocketNotifier::activated,
                this, [this] { onSigwinchPipeReady(); });
        std::signal(SIGWINCH, sigwinchHandler);
    }

    m_started = true;
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::stop()
{
    if (!m_started)
        return;

    std::signal(SIGWINCH, SIG_DFL);
    delete m_sigwinchNotifier;
    m_sigwinchNotifier = nullptr;
    delete m_stdinNotifier;
    m_stdinNotifier = nullptr;
    if (s_sigwinchPipe[0] >= 0) {
        ::close(s_sigwinchPipe[0]);
        s_sigwinchPipe[0] = -1;
    }
    if (s_sigwinchPipe[1] >= 0) {
        ::close(s_sigwinchPipe[1]);
        s_sigwinchPipe[1] = -1;
    }

    // RawMode last: ~RawMode → doRestore (idempotent) restores termios + the alt-
    // screen/cursor and emits the mouse-disable bytes if tracking is on.
    m_rawMode.reset();

    m_started = false;
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::onStdinReady()
{
    // Enough for what is pasted, and for the bytes of one key to come together.
    char buf[4096];
    const ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
    if (n > 0) {
        emit dataReceived(QByteArray(buf, int(n)));
        return;
    }
    if (n < 0 && (errno == EINTR || errno == EAGAIN))
        return;
    // The end of stdin (it may be /dev/null), or no terminal any more. It stays
    // readable for good, so asking again would never stop. The screen goes on
    // without a keyboard.
    m_stdinNotifier->setEnabled(false);
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::onSigwinchPipeReady()
{
    // Drain whatever the signal handler queued, then notify.
    char buf[64];
    while (::read(s_sigwinchPipe[0], buf, sizeof(buf)) > 0) { }
    emit sizeChanged();
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::sigwinchHandler(int)
{
    const int saved = errno;
    const char c = 1;
    [[maybe_unused]] const ssize_t n = ::write(s_sigwinchPipe[1], &c, 1);
    errno = saved;
}

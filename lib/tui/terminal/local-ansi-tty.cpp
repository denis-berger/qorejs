#include "tui/terminal/local-ansi-tty.h"
#include "tui/terminal/raw-mode.h"

#include <csignal>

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
    // Direct ::write to fd 1. LocalTtyAnsiTty is interactive-only (the
    // TuiScreenBase ctor selects HeadlessTty for the piped path), so this is
    // only reached on a real terminal.
    return ::write(STDOUT_FILENO, ansi.constData(), size_t(ansi.size())) >= 0;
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
    // atexit/8-signal restore hooks. Order matches the old initTerminal:
    // raw mode first, then input, then SIGWINCH.
    m_rawMode = std::make_unique<RawMode>(m_altScreen);

    // stdin: raw keystroke bytes → dataReceived.
    m_stdinNotifier = new QSocketNotifier(STDIN_FILENO, QSocketNotifier::Read, this);
    connect(m_stdinNotifier, &QSocketNotifier::activated,
            this, [this] { onStdinReady(); });

    // SIGWINCH (resize): self-pipe trick → sizeChanged. The handler runs in
    // async-signal context and only writes one byte to the pipe.
    if (::pipe(s_sigwinchPipe) == 0) {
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
    if (s_sigwinchPipe[0] >= 0) {
        ::close(s_sigwinchPipe[0]);
        s_sigwinchPipe[0] = -1;
    }
    if (s_sigwinchPipe[1] >= 0) {
        ::close(s_sigwinchPipe[1]);
        s_sigwinchPipe[1] = -1;
    }
    delete m_sigwinchNotifier;
    m_sigwinchNotifier = nullptr;
    delete m_stdinNotifier;
    m_stdinNotifier = nullptr;

    // RawMode last (matches the old member-destruction order): ~RawMode →
    // doRestore (idempotent) restores termios + the alt-screen/cursor and
    // emits the mouse-disable bytes if tracking is on.
    m_rawMode.reset();

    m_started = false;
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::onStdinReady()
{
    // Same read shape the screen base used to do inline: up to 64 bytes, drop
    // on EOF/error. The screen base feeds these into its KeyParser via the
    // dataReceived signal.
    char buf[64];
    ssize_t n = ::read(STDIN_FILENO, buf, sizeof(buf));
    if (n <= 0)
        return;
    emit dataReceived(QByteArray(buf, int(n)));
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::onSigwinchPipeReady()
{
    // Drain whatever the signal handler queued, then notify.
    char buf[16];
    ::read(s_sigwinchPipe[0], buf, sizeof(buf));
    emit sizeChanged();
}

// -----------------------------------------------------------------------------

void LocalTtyAnsiTty::sigwinchHandler(int)
{
    char c = 1;
    ::write(s_sigwinchPipe[1], &c, 1);
}

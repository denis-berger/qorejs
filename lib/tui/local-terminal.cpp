#include "local-terminal.h"

#include "tui/terminal/local-ansi-tty.h"
#include "tui/terminal/raw-mode.h"

// -----------------------------------------------------------------------------

TuiLocalTerminal::TuiLocalTerminal(QObject* parent)
    : QObject(parent)
    , m_tty(std::make_unique<LocalTtyAnsiTty>())
{
    connect(m_tty.get(), &LocalTtyAnsiTty::dataReceived,
            this, &TuiLocalTerminal::input);
    connect(m_tty.get(), &LocalTtyAnsiTty::sizeChanged, this, [this] {
        emit resized(cols(), rows());
    });
    connect(m_tty.get(), &LocalTtyAnsiTty::closed,
            this, &TuiLocalTerminal::closed);
}

TuiLocalTerminal::~TuiLocalTerminal()
{
    if (m_tty)
        m_tty->stop();
}

void TuiLocalTerminal::start()
{
    // What is written here comes from elsewhere and may switch mouse reports on. If
    // that end dies, the restore has to switch them off.
    setMouseTracking(true);
    m_tty->start();
}

void TuiLocalTerminal::stop()  { if (m_tty) m_tty->stop(); }

int TuiLocalTerminal::cols() const { return m_tty ? m_tty->size().width() : 80; }
int TuiLocalTerminal::rows() const { return m_tty ? m_tty->size().height() : 24; }

bool TuiLocalTerminal::isInteractive() const
{
    return m_tty && m_tty->isInteractive();
}

bool TuiLocalTerminal::write(const QByteArray& bytes)
{
    return m_tty && m_tty->write(bytes);
}

QByteArray TuiLocalTerminal::frame(int type, const QByteArray& payload)
{
    const quint32 n = quint32(payload.size());
    QByteArray f;
    f.reserve(int(n) + 5);
    f += char(quint8(type));
    f += char(quint8((n >> 24) & 0xff));
    f += char(quint8((n >> 16) & 0xff));
    f += char(quint8((n >> 8) & 0xff));
    f += char(quint8(n & 0xff));
    f += payload;
    return f;
}

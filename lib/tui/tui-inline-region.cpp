#include "tui-inline-region.h"

#include <QCoreApplication>

// -----------------------------------------------------------------------------

TuiInlineRegion::TuiInlineRegion(QObject* parent)
    : TuiScreenBase(TuiTerminalConfig::InlineBottom, parent) {}

// -----------------------------------------------------------------------------

TuiInlineRegion::~TuiInlineRegion()
{
    emitExitSequence();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::emitExitSequence()
{
    if (m_exited || !m_initDone)
        return;
    m_exited = true;

    const int termRows = m_terminal->termSize().height();

    QByteArray seq;
    if (m_clearOnExit) {
        // Erase the region, leave cursor at region top.
        int regionTop = termRows - m_regionHeight + 1;
        seq += "\x1b[";
        seq += QByteArray::number(regionTop);
        seq += ";1H\x1b[J";
    } else {
        // Move cursor below the region so the shell prompt doesn't overwrite it.
        seq += "\x1b[";
        seq += QByteArray::number(termRows);
        seq += ";1H\n";
    }
    m_terminal->tty()->write(seq);
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::setRegionHeight(int v)
{
    if (m_regionHeight == v)
        return;
    m_regionHeight = v;
    emit regionHeightChanged();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::setClearOnExit(bool v)
{
    if (m_clearOnExit == v)
        return;
    m_clearOnExit = v;
    emit clearOnExitChanged();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::componentComplete()
{
    initTerminal(/*altScreen=*/false);
    if (!m_initDone)
        return;

    // The engine (and this object) is normally leaked at process exit, so the
    // destructor's restore never runs — finalize the region on app shutdown
    // instead, which covers exit()/Qt.quit() and the raw-mode Ctrl-C path
    // (QCoreApplication::exit(0) from the terminal's interrupted signal).
    if (auto* app = QCoreApplication::instance())
        connect(app, &QCoreApplication::aboutToQuit,
                this, [this] { emitExitSequence(); });

    if (m_regionHeight <= 0) {
        qWarning("Tui.InlineRegion: regionHeight must be > 0");
        return;
    }

    if (m_rows > 0 && m_regionHeight >= m_rows) {
        m_regionHeight = m_rows - 1;
        qWarning("Tui.InlineRegion: regionHeight clamped to %d (terminal has %d rows)",
                 m_regionHeight, m_rows);
    }

    // Allocate region: emit regionHeight newlines to push existing content up.
    QByteArray alloc;
    for (int i = 0; i < m_regionHeight; ++i)
        alloc += '\n';
    m_terminal->tty()->write(alloc);

    // The back/front cell buffers are sized by the first doRender (via the
    // terminal) — present()'s first-frame force covers the initial frame.

    // Only the local controlling-terminal screen captures console.log; a remote
    // (StreamTty) InlineRegion must not seize the process-global handler (§6).
    if (m_terminal->tty()->ownsControllingTerminal()) {
        s_previousHandler = qInstallMessageHandler(tuiMessageHandler);
        s_consoleScreen = this;
    }

    doRender();
    grantInitialFocus();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::prepareRegion(int termRows)
{
    // Clamp the region to leave at least the prompt's own line visible, then
    // push the effective height to the terminal (size() folds it with the term
    // height). No regionHeightChanged here — the Q_PROPERTY NOTIFY only fires
    // from the setter; the clamp is an internal adjustment, matching the
    // original. Lifted verbatim from the old doRender clamp block.
    if (termRows > 0 && m_regionHeight >= termRows) {
        m_regionHeight = termRows - 1;
        if (!m_shrinkWarned) {
            m_shrinkWarned = true;
            qWarning("Tui.InlineRegion: regionHeight shrunk to %d", m_regionHeight);
        }
    }
    m_terminal->setRegionHeight(m_regionHeight);
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::log(const QString& text)
{
    m_terminal->log(text);
    emit logged(text);
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::onSigwinch()
{
    const QSize sz = m_terminal->termSize();
    if (sz.width() > 0)
        m_columns = sz.width();
    if (sz.height() > 0) {
        m_rows = sz.height();
        if (m_regionHeight >= m_rows) {
            m_regionHeight = m_rows - 1;
            if (!m_shrinkWarned) {
                m_shrinkWarned = true;
                qWarning("Tui.InlineRegion: regionHeight shrunk to %d", m_regionHeight);
            }
        }
    }
    scheduleRender();
}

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

    // Exiting while a modal holds the screen: the alt-screen restore is the
    // whole teardown (the tty's own restore sequence emits it), and the inline
    // cursor-below / erase would address rows in the wrong buffer.
    if (fullscreen())
        return;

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

bool TuiInlineRegion::fullscreen() const
{
    return m_terminal && m_terminal->placement() == TuiTerminalConfig::Fullscreen;
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::setFullscreen(bool v)
{
    if (!m_terminal || fullscreen() == v)
        return;
    if (!m_initDone) {
        // Before componentComplete the tty has not started, and initTerminal
        // would set alt-screen back to the placement it was built with. This is
        // a RUNTIME takeover; a document that wants the whole terminal from the
        // start should be a Screen.
        qWarning("Tui.InlineRegion: fullscreen can only be set after the "
                 "component completes");
        return;
    }
    m_terminal->setPlacement(v ? TuiTerminalConfig::Fullscreen
                               : TuiTerminalConfig::InlineBottom);
    if (!v && !m_pendingLog.isEmpty()) {
        // Back on the normal buffer: flush what the modal (or the host) logged
        // while there was no scrollback to scroll into. Write straight to the
        // terminal — log() would re-emit `logged`, but that fired already when
        // each line was buffered, so replaying must not fire it a second time.
        const QStringList pending = std::move(m_pendingLog);
        m_pendingLog.clear();
        m_pendingWarned = false;
        for (const QString& line : pending)
            m_terminal->log(line);
    }
    emit fullscreenChanged();
    scheduleRender();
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

    // Finalize the region on app shutdown, while the event loop and the
    // terminal are still whole, and not only in the destructor: a host may leak
    // its engine at exit. Covers exit()/Qt.quit() and the raw-mode Ctrl-C path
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

    // Allocate the region now on a ready tty (local: always). A StreamTty is
    // not ready until its handshake, and its socket may not even be connected
    // yet — bytes written now would be lost and the first frame would paint
    // over the peer's existing lines. prepareRegion() allocates on the first
    // ready frame instead, against the handshake's real row count.
    if (m_terminal->tty()->ready())
        allocateRegion();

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
    // While a modal holds the screen the region IS the terminal — the clamp
    // below would shrink it by a row for a prompt line that is not on screen.
    if (fullscreen())
        return;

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
    if (!m_allocated)
        allocateRegion();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::allocateRegion()
{
    // Emit regionHeight newlines to push existing content up. Once only.
    m_allocated = true;
    m_terminal->tty()->write(QByteArray(m_regionHeight, '\n'));
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::log(const QString& text)
{
    if (!m_terminal->supportsLog()) {
        // Fullscreen (a modal holds the screen): there is no scrollback to
        // scroll into and writing the text would corrupt the modal's frame.
        // Hold it for the flip back. Bounded — a runaway modal must not grow
        // this without limit.
        constexpr int kMaxPending = 2000;
        if (m_pendingLog.size() < kMaxPending) {
            m_pendingLog.append(text);
        } else if (!m_pendingWarned) {
            // Warn once per fullscreen stint — the cap is reset (and the flag
            // cleared) on the flip back, so a later stay warns again if needed.
            // The notice joins the pending ring rather than going to stderr:
            // the modal owns the screen, and uncoordinated bytes on the real
            // stderr would corrupt its frame — the exact artifact the
            // buffering exists to avoid.
            m_pendingWarned = true;
            m_pendingLog.append(
                QStringLiteral("[cli] pending log capped at %1 lines while "
                               "fullscreen; further lines are dropped until "
                               "the region returns").arg(kMaxPending));
        }
        emit logged(text);
        return;
    }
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

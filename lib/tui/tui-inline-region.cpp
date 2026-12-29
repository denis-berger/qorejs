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

    // A modal has the screen, and its restore is all that is needed: the rows below are those of the
    // other buffer.
    if (fullscreen() || m_usedHeight == 0)
        return;

    const int termRows = m_terminal->termSize().height();

    QByteArray seq;
    if (m_clearOnExit) {
        // Erase the region, leave cursor at region top.
        int regionTop = termRows - m_usedHeight + 1;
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
    if (v <= 0 && m_initDone)
        qWarning("Tui.InlineRegion: regionHeight must be > 0");
    m_regionHeight = v;
    emit regionHeightChanged();
    scheduleRender();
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
        // It has not started, and initTerminal() would set this back. What is to have the whole
        // terminal from the start is a Screen.
        qWarning("Tui.InlineRegion: fullscreen can only be set after the "
                 "component completes");
        return;
    }
    m_terminal->setPlacement(v ? TuiTerminalConfig::Fullscreen
                               : TuiTerminalConfig::InlineBottom);
    if (!v && !m_pendingLog.isEmpty()) {
        // What was logged meanwhile goes into the scrollback. Not with log(): `logged` was emitted
        // then.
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

    // When the program quits, while the event loop still runs, and not only in the destructor: a
    // host may leak its engine.
    if (auto* app = QCoreApplication::instance())
        connect(app, &QCoreApplication::aboutToQuit,
                this, [this] { emitExitSequence(); });

    if (m_regionHeight <= 0)
        qWarning("Tui.InlineRegion: regionHeight must be > 0");

    if (m_terminal->tty()->ownsControllingTerminal())
        captureMessages();

    doRender();
    grantInitialFocus();
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::prepareRegion(int termRows)
{
    // A modal has the screen: there is no line of a prompt to keep free.
    if (fullscreen())
        return;

    // A StreamTty comes here after its handshake only. What is written before is lost, and the
    // first frame would be drawn over the lines of the peer.
    const int height = fittingHeight(termRows);
    if (height > m_usedHeight) {
        claimLines(height - m_usedHeight);
    } else if (height < m_usedHeight && termRows == m_usedTermRows) {
        // The rows it gives up are above the new frame, which does not clear them.
        m_terminal->tty()->write("\x1b[" + QByteArray::number(termRows - m_usedHeight + 1)
                                 + ";1H\x1b[J");
    }
    m_usedHeight = height;
    m_usedTermRows = termRows;
    m_terminal->setRegionHeight(height);
}

// -----------------------------------------------------------------------------

int TuiInlineRegion::fittingHeight(int termRows)
{
    // No change of the property: it is what was asked for, and the region has that
    // again when the window is large enough again.
    const int wanted = qMax(1, m_regionHeight);
    const int height = termRows > 0 ? qMin(wanted, qMax(1, termRows - 1)) : wanted;
    if (height < wanted && !m_shrinkWarned) {
        m_shrinkWarned = true;
        qWarning("Tui.InlineRegion: regionHeight shrunk to %d (terminal has %d rows)",
                 height, termRows);
    }
    return height;
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::claimLines(int lines)
{
    // The first ones from where the cursor is, right below the prompt. Later ones
    // from the last row: it may be anywhere in the region.
    QByteArray seq;
    if (m_usedHeight > 0)
        seq = "\x1b[" + QByteArray::number(m_terminal->termSize().height()) + ";1H";
    m_terminal->tty()->write(seq + QByteArray(lines, '\n'));
}

// -----------------------------------------------------------------------------

void TuiInlineRegion::log(const QString& text)
{
    if (!m_terminal->supportsLog()) {
        // A modal has the screen and would be damaged: kept for later, but not without a limit.
        constexpr int kMaxPending = 2000;
        if (m_pendingLog.size() < kMaxPending) {
            m_pendingLog.append(text);
        } else if (!m_pendingWarned) {
            // Once until the region is back, and among these lines: on stderr it would damage the
            // modal.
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

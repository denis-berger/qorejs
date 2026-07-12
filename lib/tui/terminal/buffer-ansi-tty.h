#pragma once

#include "tui/terminal/ansi-tty.h"

// BufferAnsiTty — the in-process test double for TuiAnsiTty (plan §2.1).
// Captures every write() into an internal buffer (writes nothing to fd 1) and
// scripts input/resize via sendInput()/sendResize(), which emit the inherited
// dataReceived/sizeChanged signals the Screen already listens to. No
// raw-mode/SIGWINCH/stdin/termios — start()/setRawMode() are no-ops.
//
// isInteractive() deliberately returns TRUE so TuiScreenBase::initTerminal()
// runs the full input pipeline (connects dataReceived→onTtyData, registers in
// s_screens, builds the escape timer) instead of bailing — that is what makes a scripted
// keystroke reach the KeyParser and the scene. Selected by the QOREJS_TTY=buffer
// env-var seam in the TuiScreenBase ctor (test-only).
//
// Header-only: adds no signals/properties (emits inherited ones), so no
// Q_OBJECT / moc / .cpp — same shape as HeadlessTty.
class BufferAnsiTty : public TuiAnsiTty {
public:
    using TuiAnsiTty::TuiAnsiTty;

    bool write(const QByteArray& ansi) override { m_captured += ansi; return true; }
    QSize size() const override { return m_size; }
    void  setSize(QSize s) { m_size = s; }
    tui::ColorTier colorTier() const override { return tui::ColorTier::Ansi16; }
    bool isInteractive() const override { return true; }   // run the full input pipeline
    void setRawMode(bool /*on*/) override {}                // no termios
    void setAltScreen(bool /*a*/) override {}               // no alt-screen
    void start() override {}                                // no-op
    void stop() override {}                                 // no-op

    // Reverse-direction surface (drive the tty from the test):
    void sendInput(const QByteArray& bytes) override { emit dataReceived(bytes); }
    void sendResize(int cols, int rows) override { m_size = QSize(cols, rows); emit sizeChanged(); }
    QByteArray capturedOutput() const override { return m_captured; }

private:
    QByteArray m_captured;
    QSize      m_size{80, 24};
};

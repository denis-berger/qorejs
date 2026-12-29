#pragma once

#include "tui/terminal/ansi-tty.h"

// For tests, with QOREJS_TTY=buffer: keeps what is written, and keys and sizes come from
// sendInput() and sendResize(). It says that it is interactive, or the screen would not listen for
// keys.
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

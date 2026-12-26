#pragma once

#include "../tui-item.h"
#include "tui/vt/vt-parser.h"
#include "tui/input/key.h"
#include "tui/render/cell-buffer.h"

#include <QJSValue>
#include <QVariantMap>

// TuiTerminalView — a real terminal-emulator widget (QML_NAMED_ELEMENT
// `Terminal`, import Tui). It owns a VtParser and paints the live viewport;
// the device byte stream comes in through write(), and the user's keystrokes go
// out as re-encoded bytes via inputReceived(). This is the shell pane for the
// RTT terminal (examples/rtt-tui.qml), and any other byte-channel terminal.
//
// The host Screen captures the tty in raw mode and decodes key bytes into a
// KeyEvent (via KeyParser) before dispatch, so there is no raw-bytes path to a
// focused item. This widget re-encodes each KeyEvent back to the bytes a
// terminal would send (keyToBytes — the inverse of KeyParser) and forwards
// them, keeping Shift-PgUp/Dn for its own scrollback. Ctrl-C reaching the device
// needs the Screen's `interceptCtrlC: false` (see tui-terminal.cpp drainKeys);
// otherwise the terminal layer swallows 0x03 and emits `interrupted`.
class TuiTerminalView : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Terminal)

    Q_PROPERTY(int scrollback READ scrollback WRITE setScrollback NOTIFY scrollbackChanged)
    Q_PROPERTY(QString newline READ newline WRITE setNewline NOTIFY newlineChanged)

public:
    explicit TuiTerminalView(QObject* parent = nullptr);

    int  scrollback() const { return m_scrollback; }
    void setScrollback(int n);

    QString newline() const { return m_newline; }
    void setNewline(const QString& v);

    bool acceptsTab() const override { return true; }   // Tab -> device completion
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(const tui::KeyEvent& e) override;
    bool cursorInfo(int& col, int& row, int& shapeCode) const override;
    void wheelEvent(TuiMouseEvent* event) override;

    // Device stream IN: a string (UTF-8), or an ArrayBuffer or a typed array with the
    // raw bytes. One method for all of them: V4 cannot tell overloads with the same
    // number of arguments apart (quirk #11).
    Q_INVOKABLE void write(const QJSValue& data);

    // Test seam + debugger: {ch, fg, bg, attrs} of the live-viewport cell, or
    // a blank cell out of bounds. fg/bg are 0xRRGGBB or 0xFF000000 (default).
    Q_INVOKABLE QVariantMap cellAt(int col, int row) const;
    // Test seam: rows held in the scrollback history (0 when at the live bottom).
    Q_INVOKABLE int scrollbackRows() const { return m_parser.scrollbackSize(); }
    // Test seam: one row of the displayed window as text, at a scrollback offset
    // (0 = live bottom) — what the pane would show after paging back that far.
    Q_INVOKABLE QString rowText(int row, int scrollOff = 0) const;

signals:
    // Encoded keystrokes OUT -> the bound I/O sink (e.g. an RTT down channel).
    void inputReceived(const QByteArray& bytes);
    void scrollbackChanged();
    void newlineChanged();

private:
    QByteArray keyToBytes(const tui::KeyEvent& e) const;
    void scrollBy(int rows);   // Shift-PgUp / wheel: > 0 goes back into the history
    void fitParser();          // the grid is as large as the content of the item

    tui::VtParser m_parser;
    tui::CellBuffer m_view;    // reused scratch for scrollback-viewport paints
    int     m_scrollOff = 0;   // 0 = live bottom; >0 = rows back into history
    int     m_scrollback = 1000;
    QString m_newline = QStringLiteral("\r");
};

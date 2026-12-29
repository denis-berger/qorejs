#pragma once

#include "../tui-item.h"
#include "tui/vt/vt-parser.h"
#include "tui/input/key.h"
#include "tui/render/cell-buffer.h"

#include <QJSValue>
#include <QVariantMap>

// `Terminal` in QML: a terminal emulator (VtParser) for the log or the shell of a device. What the
// device sends goes into write(), what the user types comes out of inputReceived().
//
// A key arrives here as a KeyEvent and is made into bytes again (keyToBytes()). Shift+PgUp and PgDn are
// for the history. For Ctrl+C the Screen needs `interceptCtrlC: false`.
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

    // For tests: { ch, fg, bg, attrs } of a cell of the live screen, blank outside.
    Q_INVOKABLE QVariantMap cellAt(int col, int row) const;
    // For tests: how many rows the history has.
    Q_INVOKABLE int scrollbackRows() const { return m_parser.scrollbackSize(); }
    // For tests: a row that is shown, with the history scrolled back by scrollOff.
    Q_INVOKABLE QString rowText(int row, int scrollOff = 0) const;

signals:
    // What the user has typed, for the device.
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

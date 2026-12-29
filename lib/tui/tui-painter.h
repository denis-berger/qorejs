#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QList>
#include <QtQmlIntegration>

#include "tui-style.h"

namespace tui { class CellBuffer; }

// What an item draws with, in QML (paintRequested) and in C++. Positions count from the item, and
// what is outside of it is cut off. There is one for all, so it cannot be kept after the signal.
class TuiPainter : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit TuiPainter(QObject* parent = nullptr) : QObject(parent) {}

    void retarget(tui::CellBuffer* buf, int ox, int oy, int w, int h) {
        m_buf = buf; m_ox = ox; m_oy = oy; m_w = w; m_h = h;
    }

    // Colors are 0xRRGGBB or -1 for that of the terminal, attrs is of tui::CellAttr.
    Q_INVOKABLE void text(int col, int row, const QString& s,
                          int fg = -1, int bg = -1, int attrs = 0);

    // For `length` UTF-16 units from `start` on. A color of -1 changes none, attrs are added.
    struct StyleSpan {
        int start  = 0;
        int length = 0;
        int fg     = -1;
        int bg     = -1;
        int attrs  = 0;
    };

    // `s` in the style `base`, with `spans` over it.
    void styledText(int col, int row, const QString& s,
                    const tui::Style& base, const QList<StyleSpan>& spans);
    void cell(int col, int row, int ch, int fg = -1, int bg = -1, int attrs = 0);
    void fill(int ch, int fg = -1, int bg = -1, int attrs = 0);
    // The same for a script. The character is its number, or a text with it.
    Q_INVOKABLE void cell(int col, int row, const QJSValue& ch,
                          int fg = -1, int bg = -1, int attrs = 0)
    { cell(col, row, codePointOf(ch), fg, bg, attrs); }
    Q_INVOKABLE void fill(const QJSValue& ch = QJSValue(int(' ')),
                          int fg = -1, int bg = -1, int attrs = 0)
    { fill(codePointOf(ch), fg, bg, attrs); }
    static int codePointOf(const QJSValue& ch);
    // The part that is seen: of a long content in a viewport most is not.
    QRect visibleRect() const;
    // Adds attributes to a cell, and leaves the rest of it.
    Q_INVOKABLE void modifyAttrs(int col, int row, int attrs);
    Q_INVOKABLE int width() const { return m_w; }
    Q_INVOKABLE int height() const { return m_h; }

private:
    tui::CellBuffer* m_buf = nullptr;
    int m_ox = 0, m_oy = 0, m_w = 0, m_h = 0;
};

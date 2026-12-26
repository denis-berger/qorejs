#pragma once

#include <QJSValue>
#include <QObject>
#include <QString>
#include <QList>
#include <QtQmlIntegration>

#include "tui-style.h"

namespace tui { class CellBuffer; }

// Per-paint drawing surface handed to QML via TuiItem::paintRequested (and used
// directly by C++ widgets in their paint() override).  Coordinates are
// item-local (0,0 = the item's top-left); writes are offset to the item's
// absolute screen position and clipped to its rect.  A single instance is
// reused across paints (retarget()), so handlers must not retain it past the
// signal.
class TuiPainter : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit TuiPainter(QObject* parent = nullptr) : QObject(parent) {}

    void retarget(tui::CellBuffer* buf, int ox, int oy, int w, int h) {
        m_buf = buf; m_ox = ox; m_oy = oy; m_w = w; m_h = h;
    }

    // fg/bg are 0xRRGGBB ints, or -1 for the terminal default.  attrs is the
    // CellAttr bitfield (1=bold, 2=dim, 4=italic, 8=underline, 16=reverse).
    Q_INVOKABLE void text(int col, int row, const QString& s,
                          int fg = -1, int bg = -1, int attrs = 0);

    // A per-character style override over the half-open UTF-16 range
    // [start, start+length).  fg/bg apply when >= 0; attrs is OR-merged.
    struct StyleSpan {
        int start  = 0;
        int length = 0;
        int fg     = -1;
        int bg     = -1;
        int attrs  = 0;
    };

    // Draw `s` at (col,row) with `base` as the per-character starting style,
    // then overlay `spans`.  Emits maximal runs of identical style, advancing
    // the cell column by display width so wide glyphs stay aligned and
    // surrogate pairs are never split.  C++-only (paint path); not Q_INVOKABLE.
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
    // Read-modify-write: OR-merges `attrs` into the existing cell's attrs at
    // (col, row), preserving its char/fg/bg.  Item-local coords, same clip as cell().
    Q_INVOKABLE void modifyAttrs(int col, int row, int attrs);
    Q_INVOKABLE int width() const { return m_w; }
    Q_INVOKABLE int height() const { return m_h; }

private:
    tui::CellBuffer* m_buf = nullptr;
    int m_ox = 0, m_oy = 0, m_w = 0, m_h = 0;
};

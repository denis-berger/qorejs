#include "tui-painter.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"

#include <QVarLengthArray>

// -----------------------------------------------------------------------------

static uint32_t colorOrDefault(int v)
{
    return (v >= 0) ? (uint32_t(v) & 0xFFFFFFu) : tui::ColorDefault;
}

// -----------------------------------------------------------------------------

QRect TuiPainter::visibleRect() const
{
    if (!m_buf)
        return QRect();
    return QRect(m_ox, m_oy, m_w, m_h).intersected(m_buf->window()).translated(-m_ox, -m_oy);
}

// -----------------------------------------------------------------------------

int TuiPainter::codePointOf(const QJSValue& ch)
{
    if (ch.isNumber())
        return ch.toInt();
    const QVector<uint32_t> cps = tui::ucs4FromQString(ch.isString() ? ch.toString() : QString());
    return cps.isEmpty() ? ' ' : int(cps.first());
}

// -----------------------------------------------------------------------------

void TuiPainter::text(int col, int row, const QString& s, int fg, int bg,
                      int attrs)
{
    if (!m_buf || row < 0 || row >= m_h)
        return;
    m_buf->putString(m_ox + col, m_oy + row, s, colorOrDefault(fg),
                     colorOrDefault(bg), uint8_t(attrs & 0xff), m_ox + m_w, m_ox);
}

// -----------------------------------------------------------------------------

void TuiPainter::styledText(int col, int row, const QString& s,
                            const tui::Style& base, const QList<StyleSpan>& spans)
{
    if (!m_buf || row < 0 || row >= m_h)
        return;
    const int n = s.length();
    if (n == 0)
        return;
    if (spans.isEmpty()) {       // no overrides → plain fast path
        text(col, row, s, base.fg, base.bg, base.attrs);
        return;
    }

    // Resolve a per-UTF-16-index style: base, then each span in order.
    QVarLengthArray<tui::Style, 256> st(n);
    for (int i = 0; i < n; ++i)
        st[i] = base;
    for (const StyleSpan& sp : spans) {
        const int a = qMax(0, sp.start);
        const int b = int(qMin(qint64(n), qint64(sp.start) + sp.length));
        for (int i = a; i < b; ++i) {
            if (sp.fg >= 0) st[i].fg = sp.fg;
            if (sp.bg >= 0) st[i].bg = sp.bg;
            st[i].attrs |= sp.attrs;
        }
    }

    auto sameStyle = [](const tui::Style& a, const tui::Style& b) {
        return a.fg == b.fg && a.bg == b.bg && a.attrs == b.attrs;
    };

    // Emit maximal runs of identical style. Never break before a low surrogate
    // (keep a code point's two UTF-16 units together). Advance the cell column
    // by display width so wide glyphs and following runs stay aligned.
    //
    // Known edge: style is resolved per UTF-16 *index* while the column advances
    // by display *width*, so a zero-width combining mark inside a span rides its
    // base char's run. That's correct for ASCII/CJK/plain emoji; only emoji-ZWJ
    // or variation-selector sequences could nudge a style boundary off by the
    // selector's index — and the plain text() path shares the same index/width
    // split, so this is no worse than the status quo.
    int curCol = col;
    int i = 0;
    while (i < n) {
        int j = i + 1;
        while (j < n && (s.at(j).isLowSurrogate() || sameStyle(st[j], st[i])))
            ++j;
        const QString run = s.mid(i, j - i);
        m_buf->putString(m_ox + curCol, m_oy + row, run,
                         colorOrDefault(st[i].fg), colorOrDefault(st[i].bg),
                         uint8_t(st[i].attrs & 0xff), m_ox + m_w, m_ox);
        curCol += tui::textWidth(run);
        i = j;
    }
}

// -----------------------------------------------------------------------------

void TuiPainter::cell(int col, int row, int ch, int fg, int bg, int attrs)
{
    if (!m_buf || col < 0 || col >= m_w || row < 0 || row >= m_h)
        return;
    if (tui::drawnWidth(uint32_t(ch)) != 1) {
        const char32_t cp = char32_t(ch);
        text(col, row, QString::fromUcs4(&cp, 1), fg, bg, attrs);
        return;
    }
    m_buf->setCell(m_ox + col, m_oy + row,
                   {uint32_t(ch), colorOrDefault(fg), colorOrDefault(bg),
                    uint8_t(attrs & 0xff)});
}

// -----------------------------------------------------------------------------

void TuiPainter::modifyAttrs(int col, int row, int attrs)
{
    if (!m_buf || col < 0 || col >= m_w || row < 0 || row >= m_h)
        return;
    tui::Cell c = m_buf->cellAt(m_ox + col, m_oy + row);
    c.attrs |= uint8_t(attrs & 0xff);
    m_buf->setCell(m_ox + col, m_oy + row, c);
}

// -----------------------------------------------------------------------------

void TuiPainter::fill(int ch, int fg, int bg, int attrs)
{
    if (!m_buf)
        return;
    if (tui::drawnWidth(uint32_t(ch)) != 1)
        ch = ' ';       // one that takes two cells, or none
    const tui::Cell c{uint32_t(ch), colorOrDefault(fg), colorOrDefault(bg),
                uint8_t(attrs & 0xff)};
    // The item may be of any size.
    const QRect area = visibleRect().translated(m_ox, m_oy);
    for (int row = area.top(); row <= area.bottom(); ++row)
        for (int col = area.left(); col <= area.right(); ++col)
            m_buf->setCell(col, row, c);
}

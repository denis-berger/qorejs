#include "tui-painter.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"

#include <QVarLengthArray>

// -----------------------------------------------------------------------------

static uint32_t colorOrDefault(int v)
{
    return (v >= 0) ? (uint32_t(v) & 0xFFFFFFu) : tui::ColorDefault;
}

// Display width (cells) of a UTF-16 substring, combining surrogate pairs.
static int runCellWidth(const QString& s)
{
    int w = 0;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        int cw = tui::charWidth(cp);
        if (cw > 0)
            w += cw;
    }
    return w;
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
        const int b = qMin(n, sp.start + sp.length);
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
        curCol += runCellWidth(run);
        i = j;
    }
}

// -----------------------------------------------------------------------------

void TuiPainter::cell(int col, int row, int ch, int fg, int bg, int attrs)
{
    if (!m_buf || col < 0 || col >= m_w || row < 0 || row >= m_h)
        return;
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
    tui::Cell c{uint32_t(ch), colorOrDefault(fg), colorOrDefault(bg),
                uint8_t(attrs & 0xff)};
    for (int r = 0; r < m_h; ++r)
        for (int col = 0; col < m_w; ++col)
            m_buf->setCell(m_ox + col, m_oy + r, c);
}

#include "tui-painter.h"

#include "tui/render/cell-buffer.h"

// -----------------------------------------------------------------------------

static uint32_t colorOrDefault(int v)
{
    return (v >= 0) ? (uint32_t(v) & 0xFFFFFFu) : tui::ColorDefault;
}

// -----------------------------------------------------------------------------

void TuiPainter::text(int col, int row, const QString& s, int fg, int bg,
                      int attrs)
{
    if (!m_buf || row < 0 || row >= m_h)
        return;
    m_buf->putString(m_ox + col, m_oy + row, s, colorOrDefault(fg),
                     colorOrDefault(bg), uint8_t(attrs & 0xff), m_ox + m_w);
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

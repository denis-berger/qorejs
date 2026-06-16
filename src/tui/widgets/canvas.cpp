#include "canvas.h"

#include "tui/render/unicode_width.h"

// -----------------------------------------------------------------------------

TuiCanvas::TuiCanvas(QObject* parent)
    : TuiViewport(parent)
{
    m_clearPerFrame = false;
}

// -----------------------------------------------------------------------------

int TuiCanvas::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiCanvas::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiCanvas::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiCanvas::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiCanvas::clear()
{
    m_contentBuffer.clear();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiCanvas::drawText(int col, int row, const QString& text, int fg, int bg)
{
    uint32_t fgc = (fg >= 0) ? (uint32_t(fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bgc = (bg >= 0) ? (uint32_t(bg) & 0xFFFFFFu) : tui::ColorDefault;
    m_contentBuffer.putString(col, row, text, fgc, bgc);
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiCanvas::drawCell(int col, int row, int ch, int fg, int bg)
{
    uint32_t fgc = (fg >= 0) ? (uint32_t(fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bgc = (bg >= 0) ? (uint32_t(bg) & 0xFFFFFFu) : tui::ColorDefault;
    m_contentBuffer.setCell(col, row, {uint32_t(ch), fgc, bgc, 0});
    scheduleRender();
}

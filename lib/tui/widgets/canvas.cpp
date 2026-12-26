#include "canvas.h"

#include "tui/render/unicode-width.h"

// -----------------------------------------------------------------------------

TuiCanvas::TuiCanvas(QObject* parent)
    : TuiViewport(parent)
{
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
    m_drawing.resize(0, 0);
    scheduleRender();
}

// -----------------------------------------------------------------------------

// The drawing is as large as what is in it. Not without a limit: the position may come
// from anywhere.
static constexpr int kMaxCols = 2000, kMaxRows = 2000;

void TuiCanvas::drawText(int col, int row, const QString& text, int fg, int bg)
{
    const int end = int(qMin(qint64(kMaxCols), qint64(col) + tui::textWidth(text)));
    if (row < 0 || row >= kMaxRows || end <= 0 || col >= kMaxCols)
        return;
    if (end > m_drawing.cols() || row >= m_drawing.rows()) {
        // Twice as large at least, so that line after line does not copy it each time.
        tui::CellBuffer larger(
            end > m_drawing.cols() ? qBound(end, 2 * m_drawing.cols(), kMaxCols) : m_drawing.cols(),
            row >= m_drawing.rows() ? qBound(row + 1, 2 * m_drawing.rows(), kMaxRows) : m_drawing.rows());
        larger.blit(m_drawing, 0, 0, 0, 0, m_drawing.cols(), m_drawing.rows());
        m_drawing.swap(larger);
    }
    const uint32_t fgc = (fg >= 0) ? (uint32_t(fg) & 0xFFFFFFu) : tui::ColorDefault;
    const uint32_t bgc = (bg >= 0) ? (uint32_t(bg) & 0xFFFFFFu) : tui::ColorDefault;
    m_drawing.putString(col, row, text, fgc, bgc);
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiCanvas::drawCell(int col, int row, const QJSValue& ch, int fg, int bg)
{
    const char32_t cp = char32_t(TuiPainter::codePointOf(ch));
    drawText(col, row, QString::fromUcs4(&cp, 1), fg, bg);
}

// -----------------------------------------------------------------------------

void TuiCanvas::paintBackground(tui::CellBuffer& buf)
{
    const tui::Style base = themed(tui::Role::Base, m_fg, m_bg);
    const QRect view = buf.window();
    for (int row = view.top(); row <= view.bottom(); ++row) {
        for (int col = view.left(); col <= view.right(); ++col) {
            tui::Cell cell = m_drawing.cellAt(col, row);
            if (cell.fg == tui::ColorDefault && base.fg >= 0)
                cell.fg = uint32_t(base.fg) & 0xFFFFFFu;
            if (cell.bg == tui::ColorDefault && base.bg >= 0)
                cell.bg = uint32_t(base.bg) & 0xFFFFFFu;
            buf.setCell(col, row, cell);
        }
    }
}

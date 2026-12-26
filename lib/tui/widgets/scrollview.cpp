#include "scrollview.h"

#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

TuiScrollView::TuiScrollView(QObject* parent)
    : TuiViewport(parent) {}

// -----------------------------------------------------------------------------

TuiScrollView::~TuiScrollView() {}

// -----------------------------------------------------------------------------

bool TuiScrollView::showScrollBar() const
{
    return m_showScrollBar;
}

// -----------------------------------------------------------------------------

void TuiScrollView::setShowScrollBar(bool v)
{
    if (m_showScrollBar == v)
        return;
    m_showScrollBar = v;
    m_barView = {};
    emit showScrollBarChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiScrollView::barColumns(int contentHeight) const
{
    const QRect view = contentRect();
    return m_showScrollBar && view.width() > 1 && contentHeight > view.height() ? 1 : 0;
}

// -----------------------------------------------------------------------------

void TuiScrollView::paint(tui::CellBuffer& buf, tui::ColorTier tier)
{
    TuiViewport::paint(buf, tier);

    const QRect view = contentRect();
    const int vw = view.width(), vh = view.height();
    const int ch = qMax(effContentHeight(), vh);
    const int scrollY = m_scrollY.now;

    if (m_barColumns) {
        // The scrollbar thumb lives on the screen buffer at the item's rect, so
        // it draws through the painter (unlike the content, which renders into
        // the private content buffer above and is blitted in).
        const int barCol = vw - 1;
        // Scrollbar thumb reads the Muted role (fg/bg/attrs), falling back to
        // the historical dim default.
        tui::Style mu = mutedStyle(themed(tui::Role::Base));
        auto* p = beginPaint(buf, view);

        QString preset = glyphPreset(tui::Glyph::Scrollbar);
        bool unicode = unicodeGlyphs();
        bool smooth = unicode && preset != QLatin1String("pipe")
                              && preset != QLatin1String("full-block");

        if (!smooth) {
            // Whole-cell thumb: ASCII (|), explicit "pipe", or "full-block" (█)
            // are deliberate chunky/ASCII opt-outs.
            const int barRow = qBound(0, int(qint64(scrollY) * vh / ch), vh - 1);
            uint32_t thumb = tui::scrollbarThumb(preset, unicode);
            p->cell(barCol, barRow, int(thumb), mu.fg, mu.bg, uint8_t(mu.attrs));
        } else {
            // Sub-cell thumb: proportional length, positioned at half-cell (2×)
            // precision via the symmetric half-blocks ▀▄█.  (Eighth precision is
            // impossible here — Unicode has no upper-eighth block set, so a
            // thumb's top edge can't land at eighth granularity.)
            int trackH = vh * 2;
            int thumbH = qMax(2, int(qRound(double(trackH) * vh / ch)));
            int maxScroll = ch - vh;
            int posH = int(qRound(double(scrollY) / maxScroll * (trackH - thumbH)));
            posH = qBound(0, posH, trackH - thumbH);
            for (int r = 0; r < vh; ++r) {
                int top = r * 2, bot = top + 2;
                int oTop = qMax(posH, top), oBot = qMin(posH + thumbH, bot);
                if (oBot <= oTop)
                    continue;
                uint32_t g = (oBot - oTop == 2) ? U'█' : (oTop == top ? U'▀' : U'▄');
                p->cell(barCol, r, int(g), mu.fg, mu.bg, uint8_t(mu.attrs));
            }
        }
    }
}

// -----------------------------------------------------------------------------

bool TuiScrollView::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    switch (key) {
    case tui::Up:
        setScrollY(scrollY() - 1);
        return true;
    case tui::Down:
        setScrollY(scrollY() + 1);
        return true;
    case tui::PageUp:
        setScrollY(scrollY() - qMax(1, viewportHeight()));
        return true;
    case tui::PageDown:
        setScrollY(scrollY() + qMax(1, viewportHeight()));
        return true;
    case tui::Home:
        setScrollY(0);
        return true;
    case tui::End:
        setScrollY(maxScrollY());
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiScrollView::wheelEvent(TuiMouseEvent* ev)
{
    if (ev->wheelDelta() > 0)
        setScrollY(scrollY() - 3);
    else if (ev->wheelDelta() < 0)
        setScrollY(scrollY() + 3);
    ev->setAccepted(true);
}

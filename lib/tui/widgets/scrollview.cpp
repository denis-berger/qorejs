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
    emit showScrollBarChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiScrollView::applyAttachedProps()
{
    TuiItem::applyAttachedProps();
    // A scroll container is a viewport: with no size or flex hint at all it
    // should fill its parent (like ScrollView in a real toolkit), not collapse
    // to 0 — its content is laid out separately and never sizes the viewport.
    // Only kick in when the user supplied nothing: no explicit/preferred size
    // (dimension still auto), no flexGrow, no cross-axis fill (alignSelf auto).
    YGNodeRef n = yogaNode();
    auto isAuto = [](YGValue v) {
        return v.unit == YGUnitAuto || v.unit == YGUnitUndefined;
    };
    if (isAuto(YGNodeStyleGetWidth(n)) && isAuto(YGNodeStyleGetHeight(n)) &&
        YGNodeStyleGetFlexGrow(n) == 0.0f &&
        YGNodeStyleGetAlignSelf(n) == YGAlignAuto) {
        YGNodeStyleSetFlexGrow(n, 1.0f);       // fill parent's main axis
        YGNodeStyleSetAlignSelf(n, YGAlignStretch);  // fill its cross axis
    }
}

// -----------------------------------------------------------------------------

void TuiScrollView::paint(tui::CellBuffer& buf, tui::ColorTier tier)
{
    TuiViewport::paint(buf, tier);

    int inset = borderInset();
    int vw = viewportWidth(), vh = viewportHeight();
    int ch = qMax(effContentHeight(), vh);

    if (m_showScrollBar && ch > vh && vw > 0) {
        // The scrollbar thumb lives on the screen buffer at the item's rect, so
        // it draws through the painter (unlike the content, which renders into
        // the private content buffer above and is blitted in).  Item-local cols.
        int barCol = inset + vw - 1;
        // Scrollbar thumb reads the Muted role (fg/bg/attrs), falling back to
        // the historical dim default.
        tui::Style mu = mutedStyle(themed(tui::Role::Base));
        auto* p = beginPaint(buf);

        QString preset = glyphPreset(tui::Glyph::Scrollbar);
        bool unicode = unicodeGlyphs();
        bool smooth = unicode && preset != QLatin1String("pipe")
                              && preset != QLatin1String("full-block");

        if (!smooth) {
            // Whole-cell thumb: ASCII (|), explicit "pipe", or "full-block" (█)
            // are deliberate chunky/ASCII opt-outs.
            int barRow = inset + (m_scrollY * vh) / ch;
            barRow = qBound(inset, barRow, inset + vh - 1);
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
            int posH = int(qRound(double(m_scrollY) / maxScroll * (trackH - thumbH)));
            posH = qBound(0, posH, trackH - thumbH);
            for (int r = 0; r < vh; ++r) {
                int top = r * 2, bot = top + 2;
                int oTop = qMax(posH, top), oBot = qMin(posH + thumbH, bot);
                if (oBot <= oTop)
                    continue;
                uint32_t g = (oBot - oTop == 2) ? U'█' : (oTop == top ? U'▀' : U'▄');
                p->cell(barCol, inset + r, int(g), mu.fg, mu.bg, uint8_t(mu.attrs));
            }
        }
    }
}

// -----------------------------------------------------------------------------

bool TuiScrollView::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    int ch = effContentHeight();
    switch (key) {
    case tui::Up:
        setScrollY(m_scrollY - 1);
        return true;
    case tui::Down:
        setScrollY(m_scrollY + 1);
        return true;
    case tui::PageUp:
        setScrollY(m_scrollY - qMax(1, viewportHeight()));
        return true;
    case tui::PageDown:
        setScrollY(m_scrollY + qMax(1, viewportHeight()));
        return true;
    case tui::Home:
        setScrollY(0);
        return true;
    case tui::End:
        setScrollY(ch - viewportHeight());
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
        setScrollY(m_scrollY - 3);
    else if (ev->wheelDelta() < 0)
        setScrollY(m_scrollY + 3);
    ev->setAccepted(true);
}

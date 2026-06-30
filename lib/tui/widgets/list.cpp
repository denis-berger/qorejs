#include "list.h"

#include "tui/tui-painter.h"
#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

// -----------------------------------------------------------------------------

static int cellWidth(const QString& s)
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

// C++ default appearance for the Model-B delegate path.
class TuiListAppearance : public TuiItem {
public:
    explicit TuiListAppearance(TuiList* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                          float availH, YGMeasureMode hMode) {
        auto* a = static_cast<TuiListAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host) return {0, 0};
        int prefixW = a->m_host->prefixCellWidth();
        float maxW = 0;
        for (const QString& item : a->m_host->model()) {
            float w = prefixW + cellWidth(item);
            if (w > maxW) maxW = w;
        }
        return tui::scrollMeasureSize(maxW, float(a->m_host->model().size()),
                                      a->m_host->scrollFillWidth(),
                                      a->m_host->scrollFillHeight(),
                                      {availW, wMode, availH, hMode});
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || m_host->model().isEmpty()) return;

        int h = height();
        int prefW = m_host->prefixCellWidth();
        QString spaces = QString(prefW, QChar(' '));

        QString marker = m_host->prefixIsExplicit()
            ? m_host->prefix()
            : tui::marker(glyphPreset(tui::Glyph::Marker), unicodeGlyphs())
                  + QLatin1Char(' ');

        tui::Style base = themed(tui::Role::Base, m_host->fg(), m_host->bg());

        auto* p = beginPaint(buf);
        int scrollOffset = m_host->scrollOffset();
        int currentIndex = m_host->currentIndex();
        const QStringList& model = m_host->model();

        for (int r = 0; r < h; ++r) {
            int idx = scrollOffset + r;
            if (idx >= model.size()) break;

            bool selected = (idx == currentIndex);
            int rowFg = base.fg;
            int rowBg = base.bg;
            uint8_t attrs = uint8_t(base.attrs);

            if (selected) {
                tui::Style sel = themed(tui::Role::Selection, m_host->selectedFg(), m_host->selectedBg());
                if (sel.fg >= 0) rowFg = sel.fg;
                if (sel.bg >= 0) rowBg = sel.bg;
                attrs |= uint8_t(sel.attrs);
                if (m_host->hasActiveFocus()) {
                    tui::Style f = roleStyle(tui::Role::Focus);
                    bool defined = (f.fg >= 0 || f.bg >= 0 || f.attrs != 0);
                    attrs |= defined ? uint8_t(f.attrs) : uint8_t(tui::AttrReverse);
                }
            }

            p->text(0, r, selected ? marker : spaces, rowFg, rowBg, attrs);
            p->text(prefW, r, model[idx], rowFg, rowBg, attrs);
        }
    }

    TuiList* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize listMeasureFunc(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                              float availH, YGMeasureMode hMode)
{
    auto* list = static_cast<TuiList*>(YGNodeGetContext(node));
    if (!list)
        return {0, 0};

    int prefixW = list->prefixCellWidth();
    float maxW = 0;
    for (const QString& item : list->model()) {
        float w = prefixW + cellWidth(item);
        if (w > maxW)
            maxW = w;
    }

    // Defer a flex-filled axis to Yoga (scrollMeasureSize reports 0 there) so
    // the List can share the bounded axis with siblings; clamp the other axis so
    // it is bounded to its viewport and ensureVisible() can scroll instead of
    // overflowing the screen. Width clamps too so an over-long row clips.
    return tui::scrollMeasureSize(maxW, float(list->model().size()),
                                  list->scrollFillWidth(), list->scrollFillHeight(),
                                  {availW, wMode, availH, hMode});
}

// -----------------------------------------------------------------------------

TuiList::TuiList(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), listMeasureFunc);
}

// -----------------------------------------------------------------------------

QStringList TuiList::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiList::setModel(const QStringList& v)
{
    if (m_model == v)
        return;
    int oldCount = m_model.size();
    m_model = v;

    if (m_currentIndex >= m_model.size()) {
        m_currentIndex = m_model.isEmpty() ? 0 : m_model.size() - 1;
        emit currentIndexChanged();
    }
    m_scrollOffset = qBound(0, m_scrollOffset, qMax(0, m_model.size() - 1));
    ensureVisible();

    emit modelChanged();
    if (m_model.size() != oldCount)
        emit countChanged();
    emit currentItemChanged();

    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

int TuiList::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiList::setCurrentIndex(int v)
{
    v = m_model.isEmpty() ? 0 : qBound(0, v, m_model.size() - 1);
    if (m_currentIndex == v)
        return;
    m_currentIndex = v;
    ensureVisible();
    emit currentIndexChanged();
    emit currentItemChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QString TuiList::currentItem() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_model.size())
        return m_model[m_currentIndex];
    return {};
}

// -----------------------------------------------------------------------------

int TuiList::count() const
{
    return m_model.size();
}

// -----------------------------------------------------------------------------

int TuiList::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiList::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiList::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiList::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiList::selectedFg() const
{
    return m_selectedFg;
}

// -----------------------------------------------------------------------------

void TuiList::setSelectedFg(int v)
{
    if (m_selectedFg == v)
        return;
    m_selectedFg = v;
    emit selectedFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiList::selectedBg() const
{
    return m_selectedBg;
}

// -----------------------------------------------------------------------------

void TuiList::setSelectedBg(int v)
{
    if (m_selectedBg == v)
        return;
    m_selectedBg = v;
    emit selectedBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QString TuiList::prefix() const
{
    return m_prefix;
}

// -----------------------------------------------------------------------------

void TuiList::setPrefix(const QString& v)
{
    m_prefixExplicit = true;
    if (m_prefix == v)
        return;
    m_prefix = v;
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        emit prefixChanged();
        scheduleLayout();
        return;
    }
    emit prefixChanged();
}

// -----------------------------------------------------------------------------

QVariantList TuiList::highlightRanges() const { return m_highlightRanges; }

void TuiList::setHighlightRanges(const QVariantList& v)
{
    if (m_highlightRanges == v)
        return;
    m_highlightRanges = v;
    emit highlightRangesChanged();
    if (m_appearance) markAppearanceDirty(); else scheduleRender();
}

int  TuiList::highlightFg() const { return m_highlightFg; }
void TuiList::setHighlightFg(int v)
{
    if (m_highlightFg == v) return;
    m_highlightFg = v;
    emit highlightFgChanged();
    if (m_appearance) markAppearanceDirty(); else scheduleRender();
}

int  TuiList::highlightBg() const { return m_highlightBg; }
void TuiList::setHighlightBg(int v)
{
    if (m_highlightBg == v) return;
    m_highlightBg = v;
    emit highlightBgChanged();
    if (m_appearance) markAppearanceDirty(); else scheduleRender();
}

int  TuiList::highlightAttrs() const { return m_highlightAttrs; }
void TuiList::setHighlightAttrs(int v)
{
    if (m_highlightAttrs == v) return;
    m_highlightAttrs = v;
    emit highlightAttrsChanged();
    if (m_appearance) markAppearanceDirty(); else scheduleRender();
}

// -----------------------------------------------------------------------------

TuiItem* TuiList::createDefaultAppearance()
{
    return new TuiListAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiList::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || m_model.isEmpty())
        return;

    int h = height();
    int prefW = prefixCellWidth();
    QString spaces = QString(prefW, QChar(' '));

    // The selection marker: an explicit `prefix` wins; otherwise the Marker
    // glyph role supplies a 1-cell marker + a space (so the rendered width
    // stays prefW and the text column is unchanged — no relayout).
    QString marker = m_prefixExplicit
        ? m_prefix
        : tui::marker(glyphPreset(tui::Glyph::Marker), unicodeGlyphs())
              + QLatin1Char(' ');

    tui::Style base = themed(tui::Role::Base, m_fg, m_bg);

    auto* p = beginPaint(buf);
    for (int r = 0; r < h; ++r) {
        int idx = m_scrollOffset + r;
        if (idx >= m_model.size())
            break;

        bool selected = (idx == m_currentIndex);
        int rowFg = base.fg;
        int rowBg = base.bg;
        uint8_t attrs = uint8_t(base.attrs);

        if (selected) {
            tui::Style sel = themed(tui::Role::Selection, m_selectedFg, m_selectedBg);
            if (sel.fg >= 0)
                rowFg = sel.fg;
            if (sel.bg >= 0)
                rowBg = sel.bg;
            attrs |= uint8_t(sel.attrs);
            // For a selected row, Focus only contributes attrs (e.g. reverse
            // or underline) — the Selection role already provides fg/bg.
            if (hasActiveFocus()) {
                tui::Style f = roleStyle(tui::Role::Focus);
                bool defined = (f.fg >= 0 || f.bg >= 0 || f.attrs != 0);
                attrs |= defined ? uint8_t(f.attrs) : uint8_t(tui::AttrReverse);
            }
        }

        // prefix and spaces both occupy prefW cells, so the item text always
        // starts at the same column.
        p->text(0, r, selected ? marker : spaces, rowFg, rowBg, attrs);

        // Matched-character highlight for this row (positions index-aligned to
        // model). Each position becomes a length-1 span over the row's base.
        QList<TuiPainter::StyleSpan> spans;
        if (idx < m_highlightRanges.size()) {
            const QVariantList pos = m_highlightRanges.at(idx).toList();
            spans.reserve(pos.size());
            for (const QVariant& pv : pos)
                spans.append({ pv.toInt(), 1, m_highlightFg, m_highlightBg,
                               m_highlightAttrs });
        }
        tui::Style rowBase{ rowFg, rowBg, attrs };
        p->styledText(prefW, r, m_model[idx], rowBase, spans);
    }
}

// -----------------------------------------------------------------------------

bool TuiList::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    switch (key) {
    case tui::Up:
        setCurrentIndex(m_currentIndex - 1);
        return true;
    case tui::Down:
        setCurrentIndex(m_currentIndex + 1);
        return true;
    case tui::Home:
        setCurrentIndex(0);
        return true;
    case tui::End:
        setCurrentIndex(m_model.size() - 1);
        return true;
    case tui::PageUp:
        setCurrentIndex(m_currentIndex - qMax(1, height()));
        return true;
    case tui::PageDown:
        setCurrentIndex(m_currentIndex + qMax(1, height()));
        return true;
    case tui::Enter:
        emit accepted();
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiList::mousePressEvent(TuiMouseEvent* ev)
{
    int relRow = ev->y() - y();
    int idx = m_scrollOffset + relRow;
    if (idx >= 0 && idx < m_model.size())
        setCurrentIndex(idx);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiList::wheelEvent(TuiMouseEvent* ev)
{
    if (ev->wheelDelta() > 0)
        setCurrentIndex(m_currentIndex - 3);
    else if (ev->wheelDelta() < 0)
        setCurrentIndex(m_currentIndex + 3);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiList::ensureVisible()
{
    if (height() <= 0)
        return;
    if (m_currentIndex < m_scrollOffset)
        m_scrollOffset = m_currentIndex;
    else if (m_currentIndex >= m_scrollOffset + height())
        m_scrollOffset = m_currentIndex - height() + 1;
}

// -----------------------------------------------------------------------------

int TuiList::prefixCellWidth() const
{
    return cellWidth(m_prefix);
}

#include "selectionlist.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"
#include "tui/tui-glyphs.h"

#include <algorithm>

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

static const int kGlyphCols = 4;  // "[x] "

// -----------------------------------------------------------------------------

static YGSize selectionListMeasure(TuiSelectionList* host,
                                   const tui::MeasureConstraint& c)
{
    if (!host)
        return {0, 0};
    float maxW = 0;
    for (const QString& item : host->model())
        maxW = qMax(maxW, float(kGlyphCols + cellWidth(item)));
    // Defer a flex-filled axis to Yoga (scrollMeasureSize reports 0 there) so
    // the list can share the bounded axis with siblings; clamp the other axis so
    // it scrolls / clips instead of overflowing its box.
    return tui::scrollMeasureSize(maxW, float(host->model().size()),
                                  host->scrollFillWidth(),
                                  host->scrollFillHeight(), c);
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiSelectionListAppearance : public TuiItem {
public:
    explicit TuiSelectionListAppearance(TuiSelectionList* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                          float availH, YGMeasureMode hMode) {
        auto* a = static_cast<TuiSelectionListAppearance*>(YGNodeGetContext(node));
        return a ? selectionListMeasure(a->m_host, {availW, wMode, availH, hMode})
                 : YGSize{0, 0};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || m_host->model().isEmpty()) return;

        int h = height();
        bool uni = unicodeGlyphs();
        QString preset = glyphPreset(tui::Glyph::Toggle);
        tui::Style base = themed(tui::Role::Base, m_host->fg(), m_host->bg());

        auto* p = beginPaint(buf);
        int scrollOffset = m_host->scrollOffset();
        int currentIndex = m_host->currentIndex();
        const QStringList& model = m_host->model();

        for (int r = 0; r < h; ++r) {
            int idx = scrollOffset + r;
            if (idx >= model.size()) break;

            QString glyph = (m_host->isSelected(idx) ? tui::toggleOn(preset, uni)
                                                     : tui::toggleOff(preset, uni))
                            + QLatin1Char(' ');

            int rowFg = base.fg, rowBg = base.bg;
            uint8_t attrs = uint8_t(base.attrs);
            if (idx == currentIndex) {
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

            p->text(0, r, glyph, rowFg, rowBg, attrs);
            p->text(kGlyphCols, r, model[idx], rowFg, rowBg, attrs);
        }
    }

    TuiSelectionList* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize selectionListMeasureFunc(YGNodeConstRef node,
                                       float availW, YGMeasureMode wMode,
                                       float availH, YGMeasureMode hMode)
{
    return selectionListMeasure(static_cast<TuiSelectionList*>(YGNodeGetContext(node)),
                                {availW, wMode, availH, hMode});
}

// -----------------------------------------------------------------------------

TuiSelectionList::TuiSelectionList(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), selectionListMeasureFunc);
}

// -----------------------------------------------------------------------------

QStringList TuiSelectionList::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setModel(const QStringList& v)
{
    if (m_model == v)
        return;
    int oldCount = m_model.size();
    m_model = v;

    // Selection indices no longer valid past the new size are dropped.
    QSet<int> kept;
    for (int i : m_selected)
        if (i < m_model.size())
            kept.insert(i);
    bool selChanged = (kept.size() != m_selected.size());
    m_selected = kept;

    int oldCurrent = m_currentIndex;
    if (m_currentIndex >= m_model.size())
        m_currentIndex = m_model.isEmpty() ? 0 : m_model.size() - 1;
    m_scrollOffset = qBound(0, m_scrollOffset, qMax(0, m_model.size() - 1));
    ensureVisible();

    emit modelChanged();
    if (m_model.size() != oldCount)
        emit countChanged();
    if (selChanged)
        emit selectionChanged();
    if (m_currentIndex != oldCurrent)
        emit currentIndexChanged();

    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

int TuiSelectionList::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setCurrentIndex(int v)
{
    v = m_model.isEmpty() ? 0 : qBound(0, v, m_model.size() - 1);
    if (m_currentIndex == v)
        return;
    m_currentIndex = v;
    ensureVisible();
    emit currentIndexChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSelectionList::count() const
{
    return m_model.size();
}

// -----------------------------------------------------------------------------

QList<int> TuiSelectionList::selectedIndexes() const
{
    QList<int> out(m_selected.begin(), m_selected.end());
    std::sort(out.begin(), out.end());
    return out;
}

// -----------------------------------------------------------------------------

QStringList TuiSelectionList::selectedItems() const
{
    QStringList out;
    for (int i : selectedIndexes())
        out << m_model[i];
    return out;
}

// -----------------------------------------------------------------------------

int TuiSelectionList::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSelectionList::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSelectionList::selectedFg() const
{
    return m_selectedFg;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setSelectedFg(int v)
{
    if (m_selectedFg == v)
        return;
    m_selectedFg = v;
    emit selectedFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSelectionList::selectedBg() const
{
    return m_selectedBg;
}

// -----------------------------------------------------------------------------

void TuiSelectionList::setSelectedBg(int v)
{
    if (m_selectedBg == v)
        return;
    m_selectedBg = v;
    emit selectedBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

bool TuiSelectionList::isSelected(int index) const
{
    return m_selected.contains(index);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::toggle(int index)
{
    if (index < 0 || index >= m_model.size())
        return;
    if (m_selected.contains(index))
        m_selected.remove(index);
    else
        m_selected.insert(index);
    emit selectionChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiSelectionList::selectAll()
{
    if (m_selected.size() == m_model.size())
        return;
    m_selected.clear();
    for (int i = 0; i < m_model.size(); ++i)
        m_selected.insert(i);
    emit selectionChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiSelectionList::clearSelection()
{
    if (m_selected.isEmpty())
        return;
    m_selected.clear();
    emit selectionChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiItem* TuiSelectionList::createDefaultAppearance()
{
    return new TuiSelectionListAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || m_model.isEmpty())
        return;

    int h = height();
    bool uni = unicodeGlyphs();
    QString preset = glyphPreset(tui::Glyph::Toggle);
    tui::Style base = themed(tui::Role::Base, m_fg, m_bg);

    auto* p = beginPaint(buf);
    for (int r = 0; r < h; ++r) {
        int idx = m_scrollOffset + r;
        if (idx >= m_model.size())
            break;

        QString glyph = (m_selected.contains(idx) ? tui::toggleOn(preset, uni)
                                                  : tui::toggleOff(preset, uni))
                        + QLatin1Char(' ');

        int rowFg = base.fg, rowBg = base.bg;
        uint8_t attrs = uint8_t(base.attrs);
        if (idx == m_currentIndex) {
            tui::Style sel = themed(tui::Role::Selection, m_selectedFg, m_selectedBg);
            if (sel.fg >= 0)
                rowFg = sel.fg;
            if (sel.bg >= 0)
                rowBg = sel.bg;
            attrs |= uint8_t(sel.attrs);
            if (hasActiveFocus()) {
                tui::Style f = roleStyle(tui::Role::Focus);
                bool defined = (f.fg >= 0 || f.bg >= 0 || f.attrs != 0);
                attrs |= defined ? uint8_t(f.attrs) : uint8_t(tui::AttrReverse);
            }
        }

        p->text(0, r, glyph, rowFg, rowBg, attrs);
        p->text(kGlyphCols, r, m_model[idx], rowFg, rowBg, attrs);
    }
}

// -----------------------------------------------------------------------------

bool TuiSelectionList::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    switch (key) {
    case tui::Up:       setCurrentIndex(m_currentIndex - 1); return true;
    case tui::Down:     setCurrentIndex(m_currentIndex + 1); return true;
    case tui::Home:     setCurrentIndex(0); return true;
    case tui::End:      setCurrentIndex(m_model.size() - 1); return true;
    case tui::PageUp:   setCurrentIndex(m_currentIndex - qMax(1, height())); return true;
    case tui::PageDown: setCurrentIndex(m_currentIndex + qMax(1, height())); return true;
    case 0x20:          toggle(m_currentIndex); return true;   // Space
    case tui::Enter:    emit accepted(); return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::mousePressEvent(TuiMouseEvent* ev)
{
    int idx = m_scrollOffset + (ev->y() - y());
    if (idx >= 0 && idx < m_model.size()) {
        setCurrentIndex(idx);
        toggle(idx);
    }
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::wheelEvent(TuiMouseEvent* ev)
{
    if (ev->wheelDelta() > 0)
        setCurrentIndex(m_currentIndex - 3);
    else if (ev->wheelDelta() < 0)
        setCurrentIndex(m_currentIndex + 3);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiSelectionList::ensureVisible()
{
    if (height() <= 0)
        return;
    if (m_currentIndex < m_scrollOffset)
        m_scrollOffset = m_currentIndex;
    else if (m_currentIndex >= m_scrollOffset + height())
        m_scrollOffset = m_currentIndex - height() + 1;
}

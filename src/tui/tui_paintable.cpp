#include "tui_paintable.h"

#include "tui/render/cell_buffer.h"

namespace {

uint32_t colorOrDefault(int v) {
    return (v >= 0) ? (uint32_t(v) & 0xFFFFFFu) : tui::ColorDefault;
}

YGSize paintableMeasure(YGNodeConstRef node, float, YGMeasureMode,
                        float, YGMeasureMode) {
    auto* p = static_cast<TuiPaintable*>(
        static_cast<TuiItem*>(YGNodeGetContext(node)));
    if (!p) return {0, 0};
    float w = (p->contentWidth()  >= 0) ? float(p->contentWidth())  : 0.0f;
    float h = (p->contentHeight() >= 0) ? float(p->contentHeight()) : 0.0f;
    return {w, h};
}

} // namespace

// --- TuiPainter ---

void TuiPainter::text(int col, int row, const QString& s, int fg, int bg,
                      int attrs) {
    if (!m_buf || row < 0 || row >= m_h) return;
    m_buf->putString(m_ox + col, m_oy + row, s, colorOrDefault(fg),
                     colorOrDefault(bg), uint8_t(attrs & 0xff), m_ox + m_w);
}

void TuiPainter::cell(int col, int row, int ch, int fg, int bg, int attrs) {
    if (!m_buf || col < 0 || col >= m_w || row < 0 || row >= m_h) return;
    m_buf->setCell(m_ox + col, m_oy + row,
                   {uint32_t(ch), colorOrDefault(fg), colorOrDefault(bg),
                    uint8_t(attrs & 0xff)});
}

void TuiPainter::fill(int ch, int fg, int bg, int attrs) {
    if (!m_buf) return;
    tui::Cell c{uint32_t(ch), colorOrDefault(fg), colorOrDefault(bg),
                uint8_t(attrs & 0xff)};
    for (int r = 0; r < m_h; ++r)
        for (int col = 0; col < m_w; ++col)
            m_buf->setCell(m_ox + col, m_oy + r, c);
}

// --- TuiPaintable ---

TuiPaintable::TuiPaintable(QObject* parent) : TuiItem(parent) {}

int TuiPaintable::contentWidth() const { return m_contentWidth; }
void TuiPaintable::setContentWidth(int v) {
    if (m_contentWidth == v) return;
    m_contentWidth = v;
    updateMeasureFunc();
    emit contentWidthChanged();
    scheduleLayout();
}

int TuiPaintable::contentHeight() const { return m_contentHeight; }
void TuiPaintable::setContentHeight(int v) {
    if (m_contentHeight == v) return;
    m_contentHeight = v;
    updateMeasureFunc();
    emit contentHeightChanged();
    scheduleLayout();
}

QString TuiPaintable::flexDirection() const { return m_flexDirection; }
void TuiPaintable::setFlexDirection(const QString& v) {
    if (m_flexDirection == v) return;
    m_flexDirection = v;
    applyFlexStyle();
    emit flexDirectionChanged();
    scheduleLayout();
}

float TuiPaintable::spacing() const { return m_spacing; }
void TuiPaintable::setSpacing(float v) {
    if (qFuzzyCompare(1.0f + m_spacing, 1.0f + v)) return;
    m_spacing = v;
    applyFlexStyle();
    emit spacingChanged();
    scheduleLayout();
}

float TuiPaintable::padding() const { return m_padding; }
void TuiPaintable::setPadding(float v) {
    if (qFuzzyCompare(1.0f + m_padding, 1.0f + v)) return;
    m_padding = v;
    applyFlexStyle();
    emit paddingChanged();
    scheduleLayout();
}

int TuiPaintable::justifyContent() const { return m_justifyContent; }
void TuiPaintable::setJustifyContent(int v) {
    if (m_justifyContent == v) return;
    m_justifyContent = v;
    applyFlexStyle();
    emit justifyContentChanged();
    scheduleLayout();
}

int TuiPaintable::alignItems() const { return m_alignItems; }
void TuiPaintable::setAlignItems(int v) {
    if (m_alignItems == v) return;
    m_alignItems = v;
    applyFlexStyle();
    emit alignItemsChanged();
    scheduleLayout();
}

void TuiPaintable::applyFlexStyle() {
    YGNodeRef n = yogaNode();
    if (m_flexDirection == QLatin1String("row"))
        YGNodeStyleSetFlexDirection(n, YGFlexDirectionRow);
    else if (m_flexDirection == QLatin1String("column"))
        YGNodeStyleSetFlexDirection(n, YGFlexDirectionColumn);
    YGNodeStyleSetGap(n, YGGutterAll, m_spacing);
    YGNodeStyleSetPadding(n, YGEdgeAll, m_padding);
    YGNodeStyleSetJustifyContent(n, static_cast<YGJustify>(m_justifyContent));
    YGNodeStyleSetAlignItems(n, static_cast<YGAlign>(m_alignItems));
}

// A Yoga node may have a measure func XOR children — never both.  So install
// the measure func only for a sized leaf, and drop it once children appear.
void TuiPaintable::updateMeasureFunc() {
    YGNodeRef n = yogaNode();
    bool wantMeasure = childCount() == 0 &&
                       (m_contentWidth >= 0 || m_contentHeight >= 0);
    if (wantMeasure) {
        YGNodeSetMeasureFunc(n, paintableMeasure);
        YGNodeMarkDirty(n);
    } else {
        YGNodeSetMeasureFunc(n, nullptr);
    }
}

void TuiPaintable::componentComplete() {
    TuiItem::componentComplete();
    applyFlexStyle();
    updateMeasureFunc();
}

void TuiPaintable::insertChild(int index, TuiItem* child) {
    TuiItem::insertChild(index, child);
    updateMeasureFunc();  // a container can't keep a measure func
}

void TuiPaintable::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || width() <= 0 || height() <= 0) return;
    m_painter.retarget(&buf, x(), y(), width(), height());
    emit paintRequested(&m_painter);
}

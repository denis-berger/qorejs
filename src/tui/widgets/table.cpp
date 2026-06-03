#include "table.h"

#include "tui/render/cell_buffer.h"
#include "tui/render/unicode_width.h"
#include "tui/input/key.h"

namespace {

int cellWidth(const QString& s) {
    int w = 0;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        int cw = tui::charWidth(cp);
        if (cw > 0) w += cw;
    }
    return w;
}

YGSize tableMeasureFunc(YGNodeConstRef node, float, YGMeasureMode,
                        float, YGMeasureMode) {
    auto* table = static_cast<TuiTable*>(YGNodeGetContext(node));
    if (!table) return {0, 0};
    float w = float(table->totalWidth());
    float h = float(table->count() + (table->showHeader() ? 1 : 0));
    return {w, h};
}

} // namespace

TuiTable::TuiTable(QObject* parent) : TuiItem(parent) {
    YGNodeSetMeasureFunc(yogaNode(), tableMeasureFunc);
}

QVariantList TuiTable::columns() const { return m_columns; }
void TuiTable::setColumns(const QVariantList& v) {
    if (m_columns == v) return;
    m_columns = v;
    parseColumns();
    emit columnsChanged();
    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}

QVariantList TuiTable::model() const { return m_model; }
void TuiTable::setModel(const QVariantList& v) {
    if (m_model == v) return;
    int oldCount = m_model.size();
    m_model = v;

    if (m_currentIndex >= m_model.size()) {
        m_currentIndex = m_model.isEmpty() ? 0 : m_model.size() - 1;
        emit currentIndexChanged();
    }
    m_scrollOffset = qBound(0, m_scrollOffset, qMax(0, m_model.size() - 1));
    ensureVisible();

    emit modelChanged();
    if (m_model.size() != oldCount) emit countChanged();
    emit currentItemChanged();

    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}

int TuiTable::currentIndex() const { return m_currentIndex; }
void TuiTable::setCurrentIndex(int v) {
    v = m_model.isEmpty() ? 0 : qBound(0, v, m_model.size() - 1);
    if (m_currentIndex == v) return;
    m_currentIndex = v;
    ensureVisible();
    emit currentIndexChanged();
    emit currentItemChanged();
    scheduleRender();
}

QVariantMap TuiTable::currentItem() const {
    if (m_currentIndex >= 0 && m_currentIndex < m_model.size())
        return m_model[m_currentIndex].toMap();
    return {};
}

int TuiTable::count() const { return m_model.size(); }

bool TuiTable::showHeader() const { return m_showHeader; }
void TuiTable::setShowHeader(bool v) {
    if (m_showHeader == v) return;
    m_showHeader = v;
    emit showHeaderChanged();
    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}

QString TuiTable::separator() const { return m_separator; }
void TuiTable::setSeparator(const QString& v) {
    if (m_separator == v) return;
    m_separator = v;
    m_separatorWidth = cellWidth(v);
    emit separatorChanged();
    YGNodeMarkDirty(yogaNode());
    scheduleLayout();
}

int TuiTable::fg() const { return m_fg; }
void TuiTable::setFg(int v) { if (m_fg == v) return; m_fg = v; emit fgChanged(); scheduleRender(); }
int TuiTable::bg() const { return m_bg; }
void TuiTable::setBg(int v) { if (m_bg == v) return; m_bg = v; emit bgChanged(); scheduleRender(); }
int TuiTable::selectedFg() const { return m_selectedFg; }
void TuiTable::setSelectedFg(int v) { if (m_selectedFg == v) return; m_selectedFg = v; emit selectedFgChanged(); scheduleRender(); }
int TuiTable::selectedBg() const { return m_selectedBg; }
void TuiTable::setSelectedBg(int v) { if (m_selectedBg == v) return; m_selectedBg = v; emit selectedBgChanged(); scheduleRender(); }
int TuiTable::headerFg() const { return m_headerFg; }
void TuiTable::setHeaderFg(int v) { if (m_headerFg == v) return; m_headerFg = v; emit headerFgChanged(); scheduleRender(); }
int TuiTable::headerBg() const { return m_headerBg; }
void TuiTable::setHeaderBg(int v) { if (m_headerBg == v) return; m_headerBg = v; emit headerBgChanged(); scheduleRender(); }

void TuiTable::parseColumns() {
    m_colDefs.clear();
    for (const QVariant& col : m_columns) {
        QVariantMap map = col.toMap();
        ColDef def;
        def.header = map.value(QStringLiteral("header")).toString();
        def.width  = map.value(QStringLiteral("width"), 10).toInt();
        def.key    = map.value(QStringLiteral("key")).toString();
        m_colDefs.append(def);
    }
}

int TuiTable::totalWidth() const {
    if (m_colDefs.isEmpty()) return 0;
    int w = 0;
    for (const auto& col : m_colDefs)
        w += col.width;
    w += (m_colDefs.size() - 1) * m_separatorWidth;
    return w;
}

void TuiTable::paint(tui::CellBuffer& buf, tui::ColorTier) {
    if (!isVisible() || m_colDefs.isEmpty()) return;

    uint32_t fg = (m_fg >= 0) ? (uint32_t(m_fg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t bg = (m_bg >= 0) ? (uint32_t(m_bg) & 0xFFFFFFu) : tui::ColorDefault;
    uint32_t hFg = (m_headerFg >= 0) ? (uint32_t(m_headerFg) & 0xFFFFFFu) : fg;
    uint32_t hBg = (m_headerBg >= 0) ? (uint32_t(m_headerBg) & 0xFFFFFFu) : bg;
    int maxCol = (width() > 0) ? x() + width() : -1;

    int dataStartRow = 0;

    if (m_showHeader) {
        int col = x();
        for (int c = 0; c < m_colDefs.size(); ++c) {
            if (c > 0) col = buf.putString(col, y(), m_separator, hFg, hBg, tui::AttrBold, maxCol);
            int colClip = (maxCol >= 0) ? qMin(maxCol, col + m_colDefs[c].width) : col + m_colDefs[c].width;
            buf.putString(col, y(), m_colDefs[c].header, hFg, hBg, tui::AttrBold, colClip);
            col += m_colDefs[c].width;
        }
        dataStartRow = 1;
    }

    int visibleRows = height() - dataStartRow;
    for (int r = 0; r < visibleRows; ++r) {
        int idx = m_scrollOffset + r;
        if (idx >= m_model.size()) break;

        bool selected = (idx == m_currentIndex);
        uint32_t rowFg = fg;
        uint32_t rowBg = bg;
        uint8_t attrs = 0;

        if (selected) {
            if (m_selectedFg >= 0) rowFg = uint32_t(m_selectedFg) & 0xFFFFFFu;
            if (m_selectedBg >= 0) rowBg = uint32_t(m_selectedBg) & 0xFFFFFFu;
            if (hasActiveFocus()) attrs = tui::AttrReverse;
        }

        QVariantMap row = m_model[idx].toMap();
        int col = x();
        int rowY = y() + dataStartRow + r;

        for (int c = 0; c < m_colDefs.size(); ++c) {
            if (c > 0) col = buf.putString(col, rowY, m_separator, rowFg, rowBg, attrs, maxCol);
            QString val = row.value(m_colDefs[c].key).toString();
            int colClip = (maxCol >= 0) ? qMin(maxCol, col + m_colDefs[c].width) : col + m_colDefs[c].width;
            buf.putString(col, rowY, val, rowFg, rowBg, attrs, colClip);
            col += m_colDefs[c].width;
        }
    }
}

bool TuiTable::keyEvent(int key, const QString& text) {
    int headerRows = m_showHeader ? 1 : 0;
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
        setCurrentIndex(m_currentIndex - qMax(1, height() - headerRows));
        return true;
    case tui::PageDown:
        setCurrentIndex(m_currentIndex + qMax(1, height() - headerRows));
        return true;
    case tui::Enter:
        emit accepted();
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(key, text);
}

void TuiTable::mousePressEvent(TuiMouseEvent* ev) {
    int headerRows = m_showHeader ? 1 : 0;
    int relRow = ev->y() - y() - headerRows;
    int idx = m_scrollOffset + relRow;
    if (relRow >= 0 && idx >= 0 && idx < m_model.size())
        setCurrentIndex(idx);
    ev->setAccepted(true);
}

void TuiTable::wheelEvent(TuiMouseEvent* ev) {
    if (ev->wheelDelta() > 0)
        setCurrentIndex(m_currentIndex - 3);
    else if (ev->wheelDelta() < 0)
        setCurrentIndex(m_currentIndex + 3);
    ev->setAccepted(true);
}

void TuiTable::ensureVisible() {
    int visibleRows = height() - (m_showHeader ? 1 : 0);
    if (visibleRows <= 0) return;
    if (m_currentIndex < m_scrollOffset)
        m_scrollOffset = m_currentIndex;
    else if (m_currentIndex >= m_scrollOffset + visibleRows)
        m_scrollOffset = m_currentIndex - visibleRows + 1;
}

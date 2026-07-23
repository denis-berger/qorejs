#include "table.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"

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

// Truncate to at most maxCells terminal columns (wide chars straddling the
// boundary are dropped whole).  Replaces putString's per-column colClip now
// that drawing goes through the item-local painter, which only clips to the
// item rect.  Mirrors putString's codepoint handling so the result is
// cell-identical to what putString would have rendered for the same prefix:
// control codepoints (charWidth < 0) become a 1-cell '?', combining marks
// (charWidth == 0) are skipped.
static QString clipToCells(const QString& s, int maxCells)
{
    if (maxCells <= 0)
        return {};
    int w = 0;
    QString out;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        int cw = tui::charWidth(cp);
        if (cw < 0) {  // control -> '?'
            cw = 1;
            cp = uint32_t('?');
        } else if (cw == 0) {
            continue;  // combining: skip
        }
        if (w + cw > maxCells)
            break;
        w += cw;
        out += QString::fromUcs4(reinterpret_cast<const char32_t*>(&cp), 1);
    }
    return out;
}

// A cell value is usually a plain string. It may instead be a map
//   { text: string, fg?: int, bg?: int, attrs?: int }
// for per-cell styling (schema-driven views tint bool/enum/status cells, the
// table analogue of the line renderer's open-q #8 coloring). Unset fg/bg (-1)
// and attrs (0) mean "inherit the row style". Used by both paint paths below.
struct CellStyle {
    QString text;
    int fg = -1;
    int bg = -1;
    uint8_t attrs = 0;
};
static CellStyle styledCell(const QVariant& cell)
{
    CellStyle s;
    if (cell.canConvert<QVariantMap>()) {  // toMap() on a non-map is empty, so guard
        const QVariantMap m = cell.toMap();
        if (!m.isEmpty()) {
            s.text = m.value(QStringLiteral("text")).toString();
            if (m.contains(QStringLiteral("fg")))   s.fg = m.value(QStringLiteral("fg")).toInt();
            if (m.contains(QStringLiteral("bg")))   s.bg = m.value(QStringLiteral("bg")).toInt();
            if (m.contains(QStringLiteral("attrs"))) s.attrs = uint8_t(m.value(QStringLiteral("attrs")).toUInt());
            return s;
        }
    }
    s.text = cell.toString();
    return s;
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiTableAppearance : public TuiItem {
public:
    explicit TuiTableAppearance(TuiTable* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                          float availH, YGMeasureMode hMode) {
        auto* a = static_cast<TuiTableAppearance*>(YGNodeGetContext(node));
        if (!a || !a->m_host) return {0, 0};
        float w = float(a->m_host->totalWidth());
        float h = float(a->m_host->count() + (a->m_host->showHeader() ? 1 : 0));
        return tui::scrollMeasureSize(w, h, a->m_host->scrollFillWidth(),
                                      a->m_host->scrollFillHeight(),
                                      {availW, wMode, availH, hMode});
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host) return;
        int numCols = m_host->colDefCount();
        if (numCols == 0) return;

        tui::Style base = themed(tui::Role::Base, m_host->fg(), m_host->bg());

        tui::Style hd = roleStyle(tui::Role::Header);
        int hFg = (m_host->headerFg() >= 0) ? m_host->headerFg() : (hd.fg >= 0 ? hd.fg : base.fg);
        int hBg = (m_host->headerBg() >= 0) ? m_host->headerBg() : (hd.bg >= 0 ? hd.bg : base.bg);
        uint8_t hAttrs = hd.attrs ? uint8_t(hd.attrs) : uint8_t(tui::AttrBold);

        QString sep = m_host->separator();
        int sepW = m_host->separatorWidth();
        int scrollOffset = m_host->scrollOffset();
        int currentIndex = m_host->currentIndex();
        const QVariantList& model = m_host->model();

        auto* p = beginPaint(buf);
        int dataStartRow = 0;

        if (m_host->showHeader()) {
            int col = 0;
            for (int c = 0; c < numCols; ++c) {
                if (c > 0) { p->text(col, 0, sep, hFg, hBg, hAttrs); col += sepW; }
                p->text(col, 0, clipToCells(m_host->colDefHeader(c), m_host->colDefWidth(c)),
                        hFg, hBg, hAttrs);
                col += m_host->colDefWidth(c);
            }
            dataStartRow = 1;
        }

        int visibleRows = height() - dataStartRow;
        for (int r = 0; r < visibleRows; ++r) {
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

            QVariantMap row = model[idx].toMap();
            int col = 0;
            int rowRow = dataStartRow + r;

            for (int c = 0; c < numCols; ++c) {
                if (c > 0) { p->text(col, rowRow, sep, rowFg, rowBg, attrs); col += sepW; }
                // Per-cell fg/bg win over base+selection; attrs compose.
                CellStyle cs = styledCell(row.value(m_host->colDefKey(c)));
                int cf = cs.fg >= 0 ? cs.fg : rowFg;
                int cb = cs.bg >= 0 ? cs.bg : rowBg;
                uint8_t ca = uint8_t(attrs | cs.attrs);
                p->text(col, rowRow, clipToCells(cs.text, m_host->colDefWidth(c)), cf, cb, ca);
                col += m_host->colDefWidth(c);
            }
        }
    }

    TuiTable* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize tableMeasureFunc(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                               float availH, YGMeasureMode hMode)
{
    auto* table = static_cast<TuiTable*>(YGNodeGetContext(node));
    if (!table)
        return {0, 0};
    float w = float(table->totalWidth());
    float h = float(table->count() + (table->showHeader() ? 1 : 0));
    // Defer a flex-filled axis to Yoga (scrollMeasureSize reports 0 there) so
    // the table can share the bounded axis with siblings; clamp the other so it
    // scrolls vertically / clips wide columns rather than overflowing.
    return tui::scrollMeasureSize(w, h, table->scrollFillWidth(),
                                  table->scrollFillHeight(),
                                  {availW, wMode, availH, hMode});
}

// -----------------------------------------------------------------------------

TuiTable::TuiTable(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), tableMeasureFunc);
}

// -----------------------------------------------------------------------------

QVariantList TuiTable::columns() const
{
    return m_columns;
}

// -----------------------------------------------------------------------------

void TuiTable::setColumns(const QVariantList& v)
{
    if (m_columns == v)
        return;
    m_columns = v;
    parseColumns();
    emit columnsChanged();
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

QVariantList TuiTable::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiTable::setModel(const QVariantList& v)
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

int TuiTable::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiTable::setCurrentIndex(int v)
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

QVariantMap TuiTable::currentItem() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_model.size())
        return m_model[m_currentIndex].toMap();
    return {};
}

// -----------------------------------------------------------------------------

int TuiTable::count() const
{
    return m_model.size();
}

// -----------------------------------------------------------------------------

bool TuiTable::showHeader() const
{
    return m_showHeader;
}

// -----------------------------------------------------------------------------

void TuiTable::setShowHeader(bool v)
{
    if (m_showHeader == v)
        return;
    m_showHeader = v;
    emit showHeaderChanged();
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

QString TuiTable::separator() const
{
    return m_separator;
}

// -----------------------------------------------------------------------------

void TuiTable::setSeparator(const QString& v)
{
    if (m_separator == v)
        return;
    m_separator = v;
    m_separatorWidth = cellWidth(v);
    emit separatorChanged();
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

int TuiTable::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiTable::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTable::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiTable::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTable::selectedFg() const
{
    return m_selectedFg;
}

// -----------------------------------------------------------------------------

void TuiTable::setSelectedFg(int v)
{
    if (m_selectedFg == v)
        return;
    m_selectedFg = v;
    emit selectedFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTable::selectedBg() const
{
    return m_selectedBg;
}

// -----------------------------------------------------------------------------

void TuiTable::setSelectedBg(int v)
{
    if (m_selectedBg == v)
        return;
    m_selectedBg = v;
    emit selectedBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTable::headerFg() const
{
    return m_headerFg;
}

// -----------------------------------------------------------------------------

void TuiTable::setHeaderFg(int v)
{
    if (m_headerFg == v)
        return;
    m_headerFg = v;
    emit headerFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTable::headerBg() const
{
    return m_headerBg;
}

// -----------------------------------------------------------------------------

void TuiTable::setHeaderBg(int v)
{
    if (m_headerBg == v)
        return;
    m_headerBg = v;
    emit headerBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiTable::parseColumns()
{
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

// -----------------------------------------------------------------------------

int TuiTable::totalWidth() const
{
    if (m_colDefs.isEmpty())
        return 0;
    int w = 0;
    for (const auto& col : m_colDefs)
        w += col.width;
    w += (m_colDefs.size() - 1) * m_separatorWidth;
    return w;
}

// -----------------------------------------------------------------------------

TuiItem* TuiTable::createDefaultAppearance()
{
    return new TuiTableAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiTable::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || m_colDefs.isEmpty())
        return;

    tui::Style base = themed(tui::Role::Base, m_fg, m_bg);

    // Header: explicit headerFg/Bg win, else the Header role, else base; attrs
    // from the role, falling back to the historical Bold.
    tui::Style hd = roleStyle(tui::Role::Header);
    int hFg = (m_headerFg >= 0) ? m_headerFg : (hd.fg >= 0 ? hd.fg : base.fg);
    int hBg = (m_headerBg >= 0) ? m_headerBg : (hd.bg >= 0 ? hd.bg : base.bg);
    uint8_t hAttrs = hd.attrs ? uint8_t(hd.attrs) : uint8_t(tui::AttrBold);

    auto* p = beginPaint(buf);
    int dataStartRow = 0;

    if (m_showHeader) {
        int col = 0;
        for (int c = 0; c < m_colDefs.size(); ++c) {
            if (c > 0) {
                p->text(col, 0, m_separator, hFg, hBg, hAttrs);
                col += m_separatorWidth;
            }
            p->text(col, 0, clipToCells(m_colDefs[c].header, m_colDefs[c].width),
                    hFg, hBg, hAttrs);
            col += m_colDefs[c].width;
        }
        dataStartRow = 1;
    }

    int visibleRows = height() - dataStartRow;
    for (int r = 0; r < visibleRows; ++r) {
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

        QVariantMap row = m_model[idx].toMap();
        int col = 0;
        int rowRow = dataStartRow + r;

        for (int c = 0; c < m_colDefs.size(); ++c) {
            if (c > 0) {
                p->text(col, rowRow, m_separator, rowFg, rowBg, attrs);
                col += m_separatorWidth;
            }
            // Per-cell fg/bg win over base+selection; attrs compose.
            CellStyle cs = styledCell(row.value(m_colDefs[c].key));
            int cf = cs.fg >= 0 ? cs.fg : rowFg;
            int cb = cs.bg >= 0 ? cs.bg : rowBg;
            uint8_t ca = uint8_t(attrs | cs.attrs);
            p->text(col, rowRow, clipToCells(cs.text, m_colDefs[c].width), cf, cb, ca);
            col += m_colDefs[c].width;
        }
    }
}

// -----------------------------------------------------------------------------

bool TuiTable::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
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
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiTable::mousePressEvent(TuiMouseEvent* ev)
{
    int headerRows = m_showHeader ? 1 : 0;
    int relRow = ev->y() - y() - headerRows;
    int idx = m_scrollOffset + relRow;
    if (relRow >= 0 && idx >= 0 && idx < m_model.size())
        setCurrentIndex(idx);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiTable::wheelEvent(TuiMouseEvent* ev)
{
    if (ev->wheelDelta() > 0)
        setCurrentIndex(m_currentIndex - 3);
    else if (ev->wheelDelta() < 0)
        setCurrentIndex(m_currentIndex + 3);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiTable::ensureVisible()
{
    int visibleRows = height() - (m_showHeader ? 1 : 0);
    if (visibleRows <= 0)
        return;
    if (m_currentIndex < m_scrollOffset)
        m_scrollOffset = m_currentIndex;
    else if (m_currentIndex >= m_scrollOffset + visibleRows)
        m_scrollOffset = m_currentIndex - visibleRows + 1;
}

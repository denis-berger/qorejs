#include "tree.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"
#include "tui/input/key.h"

#include <functional>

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

// Full display string for a row: indent + expand/collapse glyph (or 2 blanks
// for a leaf) + label. Glyphs: ▾/▸ (unicode) or -/+ (ASCII).
static QString treeRowText(const TuiTree::Row& row, int indent, bool uni)
{
    QString s(row.depth * indent, QLatin1Char(' '));
    if (row.hasChildren) {
        if (row.expanded)
            s += uni ? QStringLiteral("▾") : QStringLiteral("-");
        else
            s += uni ? QStringLiteral("▸") : QStringLiteral("+");
        s += QLatin1Char(' ');
    } else {
        s += QStringLiteral("  ");
    }
    s += row.label;
    return s;
}

// -----------------------------------------------------------------------------

static YGSize treeMeasure(TuiTree* host, const tui::MeasureConstraint& c)
{
    if (!host)
        return {0, 0};
    bool uni = true;  // measure on the wider (unicode) glyph; footprint is 1 cell either way
    float maxW = 0;
    for (const TuiTree::Row& r : host->rows())
        maxW = qMax(maxW, float(cellWidth(treeRowText(r, host->indent(), uni))));
    // Defer a flex-filled axis to Yoga (scrollMeasureSize reports 0 there) so
    // the tree can share the bounded axis with siblings; clamp the other axis so
    // it scrolls / clips instead of overflowing its box.
    return tui::scrollMeasureSize(maxW, float(host->rows().size()),
                                  host->scrollFillWidth(),
                                  host->scrollFillHeight(), c);
}

// -----------------------------------------------------------------------------

static QString parentKey(const QString& key)
{
    int dot = key.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? QString() : key.left(dot);
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiTreeAppearance : public TuiItem {
public:
    explicit TuiTreeAppearance(TuiTree* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                          float availH, YGMeasureMode hMode) {
        auto* a = static_cast<TuiTreeAppearance*>(YGNodeGetContext(node));
        return a ? treeMeasure(a->m_host, {availW, wMode, availH, hMode})
                 : YGSize{0, 0};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host || m_host->rows().isEmpty()) return;

        int h = height();
        bool uni = unicodeGlyphs();
        tui::Style base = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        auto* p = beginPaint(buf);
        int scrollOffset = m_host->scrollOffset();
        int currentIndex = m_host->currentIndex();
        const QVector<TuiTree::Row>& rows = m_host->rows();

        for (int r = 0; r < h; ++r) {
            int idx = scrollOffset + r;
            if (idx >= rows.size()) break;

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
            p->text(0, r, treeRowText(rows[idx], m_host->indent(), uni), rowFg, rowBg, attrs);
        }
    }

    TuiTree* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize treeMeasureFunc(YGNodeConstRef node, float availW, YGMeasureMode wMode,
                              float availH, YGMeasureMode hMode)
{
    return treeMeasure(static_cast<TuiTree*>(YGNodeGetContext(node)),
                       {availW, wMode, availH, hMode});
}

// -----------------------------------------------------------------------------

TuiTree::TuiTree(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), treeMeasureFunc);
}

// -----------------------------------------------------------------------------

QVariantList TuiTree::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiTree::setModel(const QVariantList& v)
{
    m_model = v;
    seedExpanded();
    rebuild();
    m_currentIndex = m_rows.isEmpty() ? 0 : qBound(0, m_currentIndex, m_rows.size() - 1);
    m_scrollOffset = 0;
    ensureVisible();
    emit modelChanged();
    emit countChanged();
    emit currentIndexChanged();
    if (m_appearance) {
        markAppearanceDirty();
    } else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

int TuiTree::currentIndex() const
{
    return m_currentIndex;
}

// -----------------------------------------------------------------------------

void TuiTree::setCurrentIndex(int v)
{
    v = m_rows.isEmpty() ? 0 : qBound(0, v, m_rows.size() - 1);
    if (m_currentIndex == v)
        return;
    m_currentIndex = v;
    ensureVisible();
    emit currentIndexChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

QVariant TuiTree::currentNode() const
{
    if (m_currentIndex >= 0 && m_currentIndex < m_rows.size())
        return m_rows[m_currentIndex].node;
    return {};
}

// -----------------------------------------------------------------------------

int TuiTree::count() const
{
    return m_rows.size();
}

// -----------------------------------------------------------------------------

int TuiTree::indent() const
{
    return m_indent;
}

// -----------------------------------------------------------------------------

void TuiTree::setIndent(int v)
{
    if (v < 0)
        v = 0;
    if (m_indent == v)
        return;
    m_indent = v;
    emit indentChanged();
    if (m_appearance)
        markAppearanceDirty();
    else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

int TuiTree::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiTree::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTree::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiTree::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTree::selectedFg() const
{
    return m_selectedFg;
}

// -----------------------------------------------------------------------------

void TuiTree::setSelectedFg(int v)
{
    if (m_selectedFg == v)
        return;
    m_selectedFg = v;
    emit selectedFgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiTree::selectedBg() const
{
    return m_selectedBg;
}

// -----------------------------------------------------------------------------

void TuiTree::setSelectedBg(int v)
{
    if (m_selectedBg == v)
        return;
    m_selectedBg = v;
    emit selectedBgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiTree::expand(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    const Row& row = m_rows[index];
    if (!row.hasChildren || m_expanded.contains(row.key))
        return;
    m_expanded.insert(row.key);
    afterStructureChange();
    emit expandedChanged();
}

// -----------------------------------------------------------------------------

void TuiTree::collapse(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    const Row& row = m_rows[index];
    if (!m_expanded.contains(row.key))
        return;
    m_expanded.remove(row.key);
    afterStructureChange();
    emit expandedChanged();
}

// -----------------------------------------------------------------------------

void TuiTree::toggle(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    if (m_expanded.contains(m_rows[index].key))
        collapse(index);
    else
        expand(index);
}

// -----------------------------------------------------------------------------

void TuiTree::expandAll()
{
    std::function<void(const QVariantList&, const QString&)> walk =
        [&](const QVariantList& nodes, const QString& prefix) {
            for (int i = 0; i < nodes.size(); ++i) {
                QVariantMap m = nodes[i].toMap();
                QString key = prefix.isEmpty() ? QString::number(i)
                                               : prefix + QLatin1Char('.') + QString::number(i);
                QVariantList kids = m.value(QStringLiteral("children")).toList();
                if (!kids.isEmpty()) {
                    m_expanded.insert(key);
                    walk(kids, key);
                }
            }
        };
    walk(m_model, QString());
    afterStructureChange();
    emit expandedChanged();
}

// -----------------------------------------------------------------------------

void TuiTree::collapseAll()
{
    if (m_expanded.isEmpty())
        return;
    m_expanded.clear();
    afterStructureChange();
    emit expandedChanged();
}

// -----------------------------------------------------------------------------

void TuiTree::componentComplete()
{
    TuiItem::componentComplete();
    seedExpanded();
    rebuild();
    ensureVisible();
}

// -----------------------------------------------------------------------------

TuiItem* TuiTree::createDefaultAppearance()
{
    return new TuiTreeAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiTree::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible() || m_rows.isEmpty())
        return;

    int h = height();
    bool uni = unicodeGlyphs();
    tui::Style base = themed(tui::Role::Base, m_fg, m_bg);
    auto* p = beginPaint(buf);

    for (int r = 0; r < h; ++r) {
        int idx = m_scrollOffset + r;
        if (idx >= m_rows.size())
            break;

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
        p->text(0, r, treeRowText(m_rows[idx], m_indent, uni), rowFg, rowBg, attrs);
    }
}

// -----------------------------------------------------------------------------

bool TuiTree::keyEvent(const tui::KeyEvent& e)
{
    const int key = e.key;
    switch (key) {
    case tui::Up:       setCurrentIndex(m_currentIndex - 1); return true;
    case tui::Down:     setCurrentIndex(m_currentIndex + 1); return true;
    case tui::Home:     setCurrentIndex(0); return true;
    case tui::End:      setCurrentIndex(m_rows.size() - 1); return true;
    case tui::PageUp:   setCurrentIndex(m_currentIndex - qMax(1, height())); return true;
    case tui::PageDown: setCurrentIndex(m_currentIndex + qMax(1, height())); return true;
    case tui::Right: {
        if (m_currentIndex < 0 || m_currentIndex >= m_rows.size())
            return true;
        const Row& row = m_rows[m_currentIndex];
        if (row.hasChildren && !row.expanded)
            expand(m_currentIndex);
        else if (row.hasChildren && row.expanded)
            setCurrentIndex(m_currentIndex + 1);
        return true;
    }
    case tui::Left: {
        if (m_currentIndex < 0 || m_currentIndex >= m_rows.size())
            return true;
        const Row& row = m_rows[m_currentIndex];
        if (row.hasChildren && row.expanded) {
            collapse(m_currentIndex);
        } else {
            QString pk = parentKey(row.key);
            if (!pk.isEmpty()) {
                for (int i = 0; i < m_rows.size(); ++i)
                    if (m_rows[i].key == pk) {
                        setCurrentIndex(i);
                        break;
                    }
            }
        }
        return true;
    }
    case tui::Enter:
        if (m_currentIndex >= 0 && m_currentIndex < m_rows.size()
            && !m_rows[m_currentIndex].hasChildren)
            emit activated();
        return true;
    default:
        break;
    }
    return TuiItem::keyEvent(e);
}

// -----------------------------------------------------------------------------

void TuiTree::mousePressEvent(TuiMouseEvent* ev)
{
    int idx = m_scrollOffset + (ev->y() - y());
    if (idx >= 0 && idx < m_rows.size()) {
        setCurrentIndex(idx);
        const Row& row = m_rows[idx];
        int col = ev->x() - x();
        int glyphCol = row.depth * m_indent;
        if (row.hasChildren && col >= glyphCol && col <= glyphCol + 1)
            toggle(idx);
    }
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

void TuiTree::wheelEvent(TuiMouseEvent* ev)
{
    if (ev->wheelDelta() > 0)
        setCurrentIndex(m_currentIndex - 3);
    else if (ev->wheelDelta() < 0)
        setCurrentIndex(m_currentIndex + 3);
    ev->setAccepted(true);
}

// -----------------------------------------------------------------------------

QVariantList TuiTree::visibleRows() const
{
    QVariantList out;
    out.reserve(m_rows.size());
    for (const Row& r : m_rows) {
        QVariantMap m;
        m.insert(QStringLiteral("label"), r.label);
        m.insert(QStringLiteral("depth"), r.depth);
        m.insert(QStringLiteral("hasChildren"), r.hasChildren);
        m.insert(QStringLiteral("expanded"), r.expanded);
        out.append(m);
    }
    return out;
}

// -----------------------------------------------------------------------------

void TuiTree::rebuild()
{
    m_rows.clear();
    std::function<void(const QVariantList&, int, const QString&)> walk =
        [&](const QVariantList& nodes, int depth, const QString& prefix) {
            if (depth > 100)
                return;  // guard deep/cyclic models
            for (int i = 0; i < nodes.size(); ++i) {
                QVariantMap m = nodes[i].toMap();
                QString key = prefix.isEmpty() ? QString::number(i)
                                               : prefix + QLatin1Char('.') + QString::number(i);
                QVariantList kids = m.value(QStringLiteral("children")).toList();
                bool hasKids = !kids.isEmpty();
                bool exp = m_expanded.contains(key);
                m_rows.append(Row{ m.value(QStringLiteral("label")).toString(),
                                   depth, hasKids, exp, key, m });
                if (hasKids && exp)
                    walk(kids, depth + 1, key);
            }
        };
    walk(m_model, 0, QString());
}

// -----------------------------------------------------------------------------

void TuiTree::seedExpanded()
{
    m_expanded.clear();
    std::function<void(const QVariantList&, const QString&)> walk =
        [&](const QVariantList& nodes, const QString& prefix) {
            for (int i = 0; i < nodes.size(); ++i) {
                QVariantMap m = nodes[i].toMap();
                QString key = prefix.isEmpty() ? QString::number(i)
                                               : prefix + QLatin1Char('.') + QString::number(i);
                if (m.value(QStringLiteral("expanded")).toBool())
                    m_expanded.insert(key);
                walk(m.value(QStringLiteral("children")).toList(), key);
            }
        };
    walk(m_model, QString());
}

// -----------------------------------------------------------------------------

void TuiTree::afterStructureChange()
{
    int oldCount = m_rows.size();
    int oldCurrent = m_currentIndex;
    rebuild();
    m_currentIndex = m_rows.isEmpty() ? 0 : qBound(0, m_currentIndex, m_rows.size() - 1);
    ensureVisible();
    if (m_rows.size() != oldCount)
        emit countChanged();
    if (m_currentIndex != oldCurrent)
        emit currentIndexChanged();
    if (m_appearance)
        markAppearanceDirty();
    else {
        YGNodeMarkDirty(yogaNode());
        scheduleLayout();
    }
}

// -----------------------------------------------------------------------------

void TuiTree::ensureVisible()
{
    if (height() <= 0)
        return;
    if (m_currentIndex < m_scrollOffset)
        m_scrollOffset = m_currentIndex;
    else if (m_currentIndex >= m_scrollOffset + height())
        m_scrollOffset = m_currentIndex - height() + 1;
}

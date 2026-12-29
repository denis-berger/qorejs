#include "table.h"

#include "tui/render/unicode-width.h"

// -----------------------------------------------------------------------------

// As much of `s` as fits into `cells`. A wide character that does not is left out.
static QString clipToCells(const QString& s, int cells)
{
    int used = 0;
    QString out;
    for (uint32_t cp : tui::ucs4FromQString(s)) {
        used += tui::drawnWidth(cp);
        if (used > cells)
            break;
        const char32_t ch = cp;
        out += QString::fromUcs4(&ch, 1);
    }
    return out;
}

// -----------------------------------------------------------------------------

TuiTable::TuiTable(QObject* parent)
    : TuiRowView(parent)
{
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
    lookChanged();
    emit columnsChanged();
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
    const int oldCount = m_model.size();
    m_model = v;
    const bool moved = fitCurrentIndex();
    lookChanged();

    emit modelChanged();
    if (m_model.size() != oldCount)
        emit countChanged();
    if (moved)
        emit currentIndexChanged();
    emit currentItemChanged();
}

// -----------------------------------------------------------------------------

QVariantMap TuiTable::currentItem() const
{
    return m_model.value(m_currentIndex).toMap();
}

// -----------------------------------------------------------------------------

void TuiTable::emitCurrentChanged()
{
    emit currentIndexChanged();
    emit currentItemChanged();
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
    fitWindow();
    lookChanged();
    emit showHeaderChanged();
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
    m_separatorWidth = tui::textWidth(v);
    lookChanged();
    emit separatorChanged();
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
    for (const QVariant& col : std::as_const(m_columns)) {
        const QVariantMap map = col.toMap();
        ColDef def;
        def.header = map.value(QStringLiteral("header")).toString();
        def.width  = qBound(0, map.value(QStringLiteral("width"), 10).toInt(), 10000);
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

tui::Style TuiTable::headerStyle() const
{
    // headerFg and headerBg first, then the Header role, then the base. Bold if the role has no
    // attributes.
    const tui::Style base = themed(tui::Role::Base, fg(), bg());
    tui::Style s = roleStyle(tui::Role::Header);
    s.fg = m_headerFg >= 0 ? m_headerFg : (s.fg >= 0 ? s.fg : base.fg);
    s.bg = m_headerBg >= 0 ? m_headerBg : (s.bg >= 0 ? s.bg : base.bg);
    if (!s.attrs)
        s.attrs = tui::AttrBold;
    return s;
}

// -----------------------------------------------------------------------------

// A cell is a text or a number, or a map { text, fg?, bg?, attrs? } with a style of its
// own. Its colors win over those of the row, its attributes are added.
TuiTable::Cell TuiTable::cellOf(const QVariant& value, int width, const tui::Style& row) const
{
    Cell cell{QString(), row};
    const QVariantMap map = value.canConvert<QVariantMap>() ? value.toMap() : QVariantMap();
    if (map.isEmpty()) {
        cell.text = clipToCells(value.toString(), width);
        return cell;
    }
    cell.text = clipToCells(map.value(QStringLiteral("text")).toString(), width);
    const int fg = map.value(QStringLiteral("fg"), -1).toInt();
    const int bg = map.value(QStringLiteral("bg"), -1).toInt();
    if (fg >= 0)
        cell.style.fg = fg;
    if (bg >= 0)
        cell.style.bg = bg;
    cell.style.attrs |= map.value(QStringLiteral("attrs")).toInt() & 0xff;
    return cell;
}

// -----------------------------------------------------------------------------

QVariantMap TuiTable::cellLook(int row, int column) const
{
    if (column < 0 || column >= m_colDefs.size() || row >= m_model.size())
        return {};
    const ColDef& def = m_colDefs.at(column);
    const Cell cell = row < 0
        ? cellOf(def.header, def.width, headerStyle())
        : cellOf(m_model.at(row).toMap().value(def.key), def.width, rowStyleOf(row));
    return {{QStringLiteral("text"), cell.text}, {QStringLiteral("fg"), cell.style.fg},
            {QStringLiteral("bg"), cell.style.bg}, {QStringLiteral("attrs"), cell.style.attrs}};
}

// -----------------------------------------------------------------------------

void TuiTable::drawCells(TuiPainter* p, int line, const QVector<Cell>& cells,
                         const tui::Style& row)
{
    int col = 0;
    for (int c = 0; c < cells.size(); ++c) {
        if (c > 0) {
            p->text(col, line, m_separator, row.fg, row.bg, row.attrs);
            col += m_separatorWidth;
        }
        const Cell& cell = cells.at(c);
        p->text(col, line, cell.text, cell.style.fg, cell.style.bg, cell.style.attrs);
        col += m_colDefs.at(c).width;
    }
}

// -----------------------------------------------------------------------------

void TuiTable::drawHeader(TuiPainter* p)
{
    const tui::Style style = headerStyle();
    QVector<Cell> cells;
    for (const ColDef& def : std::as_const(m_colDefs))
        cells.append(cellOf(def.header, def.width, style));
    drawCells(p, 0, cells, style);
}

// -----------------------------------------------------------------------------

void TuiTable::drawRow(TuiPainter* p, int line, int index, const tui::Style& style)
{
    const QVariantMap row = m_model.at(index).toMap();
    QVector<Cell> cells;
    for (const ColDef& def : std::as_const(m_colDefs))
        cells.append(cellOf(row.value(def.key), def.width, style));
    drawCells(p, line, cells, style);
}

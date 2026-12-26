#include "tree.h"

#include "tui/input/key.h"
#include "tui/render/unicode-width.h"

#include <QPointer>

#include <functional>

// -----------------------------------------------------------------------------

static QString parentKey(const QString& key)
{
    int dot = key.lastIndexOf(QLatin1Char('.'));
    return dot < 0 ? QString() : key.left(dot);
}

// -----------------------------------------------------------------------------

// Call `visit(node, children, depth, key)` for the nodes in their order. It returns whether
// to go into the children.
using Visitor = std::function<bool(const QVariantMap& node, const QVariantList& children,
                                   int depth, const QString& key)>;

static void walk(const QVariantList& nodes, const Visitor& visit, int depth = 0,
                 const QString& prefix = QString())
{
    for (int i = 0; i < nodes.size(); ++i) {
        const QVariantMap node = nodes.at(i).toMap();
        const QVariantList children = node.value(QStringLiteral("children")).toList();
        const QString key = prefix + QString::number(i);
        if (visit(node, children, depth, key))
            walk(children, visit, depth + 1, key + QLatin1Char('.'));
    }
}

// -----------------------------------------------------------------------------

TuiTree::TuiTree(QObject* parent)
    : TuiRowView(parent)
{
}

// -----------------------------------------------------------------------------

QVariantList TuiTree::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

void TuiTree::setModel(const QVariantList& v)
{
    // The same nodes again: what the user opened stays open.
    if (m_model == v)
        return;
    const int oldCount = m_rows.size();
    m_model = v;
    m_expanded.clear();
    walk(m_model, [this](const QVariantMap& node, const QVariantList&, int, const QString& key) {
        if (node.value(QStringLiteral("expanded")).toBool())
            m_expanded.insert(key);
        return true;
    });
    rebuild();
    const bool moved = fitCurrentIndex();
    lookChanged();

    emit modelChanged();
    if (m_rows.size() != oldCount)
        emit countChanged();
    if (moved)
        emit currentIndexChanged();
    emit currentNodeChanged();
}

// -----------------------------------------------------------------------------

QVariant TuiTree::currentNode() const
{
    if (m_currentIndex < m_rows.size())
        return m_rows.at(m_currentIndex).node;
    return {};
}

// -----------------------------------------------------------------------------

void TuiTree::emitCurrentChanged()
{
    emit currentIndexChanged();
    emit currentNodeChanged();
}

// -----------------------------------------------------------------------------

int TuiTree::indent() const
{
    return m_indent;
}

// -----------------------------------------------------------------------------

void TuiTree::setIndent(int v)
{
    v = qMax(0, v);
    if (m_indent == v)
        return;
    m_indent = v;
    lookChanged();
    emit indentChanged();
}

// -----------------------------------------------------------------------------

void TuiTree::expand(int index)
{
    if (index < 0 || index >= m_rows.size() || !m_rows.at(index).hasChildren)
        return;
    QSet<QString> expanded = m_expanded;
    expanded.insert(m_rows.at(index).key);
    setExpanded(expanded);
}

// -----------------------------------------------------------------------------

void TuiTree::collapse(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    QSet<QString> expanded = m_expanded;
    expanded.remove(m_rows.at(index).key);
    setExpanded(expanded);
}

// -----------------------------------------------------------------------------

void TuiTree::toggle(int index)
{
    if (index < 0 || index >= m_rows.size())
        return;
    if (m_rows.at(index).expanded)
        collapse(index);
    else
        expand(index);
}

// -----------------------------------------------------------------------------

void TuiTree::expandAll()
{
    QSet<QString> expanded = m_expanded;
    walk(m_model, [&expanded](const QVariantMap&, const QVariantList& children, int,
                              const QString& key) {
        if (!children.isEmpty())
            expanded.insert(key);
        return true;
    });
    setExpanded(expanded);
}

// -----------------------------------------------------------------------------

void TuiTree::collapseAll()
{
    setExpanded({});
}

// -----------------------------------------------------------------------------

void TuiTree::setExpanded(const QSet<QString>& expanded)
{
    if (m_expanded == expanded)
        return;
    const int oldCount = m_rows.size();
    const int oldIndex = m_currentIndex;
    const QString oldKey = m_rows.value(m_currentIndex).key;
    m_expanded = expanded;
    rebuild();
    QString key = oldKey;
    int index = indexOfKey(key);
    while (index < 0 && !key.isEmpty()) {
        key = parentKey(key);
        index = indexOfKey(key);
    }
    m_currentIndex = qMax(0, index);
    fitWindow();
    lookChanged();

    if (m_rows.size() != oldCount)
        emit countChanged();
    if (m_currentIndex != oldIndex)
        emit currentIndexChanged();
    if (key != oldKey)
        emit currentNodeChanged();
    emit expandedChanged();
}

// -----------------------------------------------------------------------------

int TuiTree::indexOfKey(const QString& key) const
{
    for (int i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).key == key)
            return i;
    return -1;
}

// -----------------------------------------------------------------------------

void TuiTree::rebuild()
{
    m_rows.clear();
    walk(m_model, [this](const QVariantMap& node, const QVariantList& children, int depth,
                         const QString& key) {
        const bool open = !children.isEmpty() && m_expanded.contains(key);
        m_rows.append(Row{node.value(QStringLiteral("label")).toString(), depth,
                          !children.isEmpty(), open, key, node});
        return open;
    });
}

// -----------------------------------------------------------------------------

// Indent, a glyph for open or closed (blank for a leaf), and the label.
QString TuiTree::rowText(const Row& row, bool unicode) const
{
    QString glyph = QStringLiteral(" ");
    if (row.hasChildren && row.expanded)
        glyph = unicode ? QStringLiteral("▾") : QStringLiteral("-");
    else if (row.hasChildren)
        glyph = unicode ? QStringLiteral("▸") : QStringLiteral("+");
    return QString(row.depth * m_indent, QLatin1Char(' ')) + glyph + QLatin1Char(' ') + row.label;
}

// -----------------------------------------------------------------------------

int TuiTree::rowWidth() const
{
    int width = 0;
    for (const Row& row : m_rows)
        width = qMax(width, row.depth * m_indent + 2 + tui::textWidth(row.label));
    return width;
}

// -----------------------------------------------------------------------------

void TuiTree::drawRow(TuiPainter* p, int line, int index, const tui::Style& style)
{
    p->text(0, line, rowText(m_rows.at(index), unicodeGlyphs()), style.fg, style.bg, style.attrs);
}

// -----------------------------------------------------------------------------

void TuiTree::rowEntered()
{
    if (m_currentIndex < m_rows.size() && !m_rows.at(m_currentIndex).hasChildren)
        emit activated();
}

// -----------------------------------------------------------------------------

bool TuiTree::keyEvent(const tui::KeyEvent& e)
{
    if (e.key != tui::Right && e.key != tui::Left)
        return TuiRowView::keyEvent(e);
    if (m_currentIndex >= m_rows.size())
        return true;
    const Row row = m_rows.at(m_currentIndex);
    if (e.key == tui::Right) {
        if (row.expanded)
            moveTo(m_currentIndex + 1);
        else
            expand(m_currentIndex);
    } else if (row.expanded) {
        collapse(m_currentIndex);
    } else {
        const int parent = indexOfKey(parentKey(row.key));
        if (parent >= 0)
            moveTo(parent);
    }
    return true;
}

// -----------------------------------------------------------------------------

void TuiTree::rowPressed(int index, int col)
{
    const Row row = m_rows.at(index);
    const QPointer<TuiTree> guard(this);
    moveTo(index);
    if (!guard)
        return;
    // A handler may have changed the rows.
    const int glyphCol = row.depth * m_indent;
    if (col >= glyphCol && col <= glyphCol + 1 && m_rows.value(index).key == row.key)
        toggle(index);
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

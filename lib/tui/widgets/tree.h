#pragma once

#include "row-view.h"
#include <QVariantList>
#include <QVariantMap>
#include <QSet>
#include <QVector>

// Hierarchical list. A node is a map { label: string, children?: [node],
// expanded?: bool, data?: any }; `model` is the root's children. The rows are the nodes
// whose ancestors are all expanded.
class TuiTree : public TuiRowView {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tree)

    Q_PROPERTY(QVariantList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QVariant currentNode READ currentNode NOTIFY currentNodeChanged)
    Q_PROPERTY(int indent READ indent WRITE setIndent NOTIFY indentChanged)

public:
    explicit TuiTree(QObject* parent = nullptr);

    QVariantList model() const;
    void         setModel(const QVariantList& v);
    QVariant     currentNode() const;
    int          indent() const;
    void         setIndent(int v);

    Q_INVOKABLE void expand(int index);
    Q_INVOKABLE void collapse(int index);
    Q_INVOKABLE void toggle(int index);
    Q_INVOKABLE void expandAll();
    Q_INVOKABLE void collapseAll();

    // All rows as maps {label, depth, hasChildren, expanded}, for the look of a skin.
    Q_INVOKABLE QVariantList visibleRows() const;

    bool keyEvent(const tui::KeyEvent& e) override;

signals:
    void modelChanged();
    void currentNodeChanged();
    void indentChanged();
    void activated();        // Enter on a leaf
    void expandedChanged();

protected:
    QString skinRoleName() const override { return QStringLiteral("Tree"); }
    int     rowCount() const override { return m_rows.size(); }
    int     rowWidth() const override;
    void    drawRow(TuiPainter* p, int line, int index, const tui::Style& style) override;
    void    rowEntered() override;
    void    rowPressed(int index, int col) override;
    void    emitCurrentChanged() override;

private:
    struct Row {
        QString     label;
        int         depth = 0;
        bool        hasChildren = false;
        bool        expanded = false;
        QString     key;        // dotted index path, e.g. "0.2.1"
        QVariantMap node;
    };

    QString rowText(const Row& row, bool unicode) const;
    int     indexOfKey(const QString& key) const;
    void    rebuild();          // the rows, from m_model and m_expanded
    // Make `expanded` the open nodes. The current one stays the current one, or the
    // nearest around it that is still there.
    void    setExpanded(const QSet<QString>& expanded);

    QVariantList  m_model;
    QVector<Row>  m_rows;
    QSet<QString> m_expanded;
    int           m_indent = 2;
};

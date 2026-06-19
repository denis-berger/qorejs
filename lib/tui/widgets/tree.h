#pragma once

#include "../tui-item.h"
#include <QVariantList>
#include <QVariantMap>
#include <QSet>
#include <QVector>

class TuiTreeAppearance;  // C++ default appearance (defined in tree.cpp)

// Hierarchical list. A node is a map { label: string, children?: [node],
// expanded?: bool, data?: any }; `model` is the root's children. Expanded
// nodes are flattened into a visible row list that reuses List-style scrolling
// and cursor navigation.
class TuiTree : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Tree)

    Q_PROPERTY(QVariantList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(QVariant currentNode READ currentNode NOTIFY currentIndexChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int indent READ indent WRITE setIndent NOTIFY indentChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(int selectedFg READ selectedFg WRITE setSelectedFg NOTIFY selectedFgChanged)
    Q_PROPERTY(int selectedBg READ selectedBg WRITE setSelectedBg NOTIFY selectedBgChanged)

public:
    explicit TuiTree(QObject* parent = nullptr);

    // A flattened visible row.
    struct Row {
        QString     label;
        int         depth = 0;
        bool        hasChildren = false;
        bool        expanded = false;
        QString     key;        // dotted index path, e.g. "0.2.1"
        QVariantMap node;
    };

    QVariantList model() const;
    void         setModel(const QVariantList& v);
    int          currentIndex() const;
    void         setCurrentIndex(int v);
    QVariant     currentNode() const;
    int          count() const;
    int          indent() const;       void setIndent(int v);
    int          fg() const;           void setFg(int v);
    int          bg() const;           void setBg(int v);
    int          selectedFg() const;   void setSelectedFg(int v);
    int          selectedBg() const;   void setSelectedBg(int v);

    Q_INVOKABLE void expand(int index);
    Q_INVOKABLE void collapse(int index);
    Q_INVOKABLE void toggle(int index);
    Q_INVOKABLE void expandAll();
    Q_INVOKABLE void collapseAll();

    const QVector<Row>& rows() const { return m_rows; }
    Q_INVOKABLE int scrollOffset() const { return m_scrollOffset; }
    // Flattened visible rows as maps {label, depth, hasChildren, expanded} for a
    // QML skin appearance to render. Mirrors the C++ appearance's row walk.
    Q_INVOKABLE QVariantList visibleRows() const;

    void componentComplete() override;
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void modelChanged();
    void currentIndexChanged();
    void countChanged();
    void indentChanged();
    void fgChanged();
    void bgChanged();
    void selectedFgChanged();
    void selectedBgChanged();
    void activated();        // Enter on a leaf
    void expandedChanged();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Tree"); }
    TuiItem* createDefaultAppearance() override;

private:
    void rebuild();          // re-flatten m_model honoring m_expanded
    void seedExpanded();     // collect `expanded:true` keys from the model
    void ensureVisible();
    void afterStructureChange();   // rebuild + relayout + clamp cursor

    QVariantList m_model;
    QVector<Row> m_rows;
    QSet<QString> m_expanded;
    int m_currentIndex = 0;
    int m_indent = 2;
    int m_fg = -1, m_bg = -1, m_selectedFg = -1, m_selectedBg = -1;
    int m_scrollOffset = 0;
};

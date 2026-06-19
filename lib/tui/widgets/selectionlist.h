#pragma once

#include "../tui-item.h"
#include <QStringList>
#include <QSet>

class TuiSelectionListAppearance;  // C++ default appearance (defined in .cpp)

// Multi-select list. A cursor (currentIndex) moves with the arrows; Space
// toggles the cursor row's checkbox. Distinct from List, whose single
// currentIndex IS the selection.
class TuiSelectionList : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(SelectionList)

    Q_PROPERTY(QStringList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QList<int> selectedIndexes READ selectedIndexes NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selectedItems READ selectedItems NOTIFY selectionChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    Q_PROPERTY(int selectedFg READ selectedFg WRITE setSelectedFg NOTIFY selectedFgChanged)
    Q_PROPERTY(int selectedBg READ selectedBg WRITE setSelectedBg NOTIFY selectedBgChanged)

public:
    explicit TuiSelectionList(QObject* parent = nullptr);

    QStringList model() const;
    void        setModel(const QStringList& v);
    int         currentIndex() const;
    void        setCurrentIndex(int v);
    int         count() const;
    QList<int>  selectedIndexes() const;
    QStringList selectedItems() const;
    int         fg() const;       void setFg(int v);
    int         bg() const;       void setBg(int v);
    int         selectedFg() const; void setSelectedFg(int v);
    int         selectedBg() const; void setSelectedBg(int v);

    Q_INVOKABLE void toggle(int index);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool isSelected(int index) const;

    Q_INVOKABLE int scrollOffset() const { return m_scrollOffset; }

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void modelChanged();
    void currentIndexChanged();
    void countChanged();
    void selectionChanged();
    void fgChanged();
    void bgChanged();
    void selectedFgChanged();
    void selectedBgChanged();
    void accepted();

protected:
    QString  skinRoleName() const override { return QStringLiteral("SelectionList"); }
    TuiItem* createDefaultAppearance() override;

private:
    void ensureVisible();

    QStringList m_model;
    QSet<int>   m_selected;
    int         m_currentIndex = 0;
    int         m_fg = -1;
    int         m_bg = -1;
    int         m_selectedFg = -1;
    int         m_selectedBg = -1;
    int         m_scrollOffset = 0;
};

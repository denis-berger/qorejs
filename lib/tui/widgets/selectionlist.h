#pragma once

#include "row-view.h"
#include <QStringList>
#include <QSet>

// Multi-select list. A cursor (currentIndex) moves with the arrows; Space
// toggles the cursor row's checkbox. Distinct from List, whose single
// currentIndex IS the selection.
class TuiSelectionList : public TuiRowView {
    Q_OBJECT
    QML_NAMED_ELEMENT(SelectionList)

    Q_PROPERTY(QStringList model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QList<int> selectedIndexes READ selectedIndexes NOTIFY selectionChanged)
    Q_PROPERTY(QStringList selectedItems READ selectedItems NOTIFY selectionChanged)

public:
    explicit TuiSelectionList(QObject* parent = nullptr);

    QStringList model() const;
    void        setModel(const QStringList& v);
    QList<int>  selectedIndexes() const;
    QStringList selectedItems() const;

    Q_INVOKABLE void toggle(int index);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool isSelected(int index) const;

    bool keyEvent(const tui::KeyEvent& e) override;

signals:
    void modelChanged();
    void selectionChanged();
    void accepted();

protected:
    QString skinRoleName() const override { return QStringLiteral("SelectionList"); }
    int     rowCount() const override { return m_model.size(); }
    int     rowWidth() const override;
    void    drawRow(TuiPainter* p, int line, int index, const tui::Style& style) override;
    void    rowEntered() override { emit accepted(); }
    void    rowPressed(int index, int col) override;

private:
    QStringList m_model;
    QSet<int>   m_selected;
};

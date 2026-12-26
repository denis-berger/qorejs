#pragma once

#include "tui-item.h"

// The named containers are an Item with its layout properties preset.

// Horizontal flexbox container.
class TuiHbox : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Hbox)

public:
    explicit TuiHbox(QObject* parent = nullptr);
};

// Vertical flexbox container.
class TuiVbox : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Vbox)

public:
    explicit TuiVbox(QObject* parent = nullptr);
};

// Grid container — items flow left-to-right, wrapping into rows.
class TuiGrid : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Grid)

    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)

public:
    explicit TuiGrid(QObject* parent = nullptr);

    int   columns() const;
    void  setColumns(int v);

    void applyLayoutResults() override;

signals:
    void columnsChanged();

protected:
    void childInserted(TuiItem* child) override;
    void childRemoved(TuiItem* child) override;

private:
    void updateBasis();

    int   m_columns = 2;
    float m_basis = 50;    // width of a column in percent of the inner width
};

// Content switcher — shows exactly one of its pages at a time (currentIndex).
// Every child is a page, except a Repeater (what it makes are pages) and a Popup.
class TuiStack : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Stack)

    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit TuiStack(QObject* parent = nullptr);

    int currentIndex() const;
    void setCurrentIndex(int v);
    int count() const;

    void componentComplete() override;
    void applyAttachedProps() override;

signals:
    void currentIndexChanged();
    void countChanged();

protected:
    void childInserted(TuiItem* child) override;
    void childRemoved(TuiItem* child) override;

private:
    QVector<TuiItem*> pages() const;
    void applyDisplayStates();
    void updateCount();

    int  m_currentIndex = 0;
    int  m_count = 0;
    bool m_pagesChanged = false;    // since applyDisplayStates()
};

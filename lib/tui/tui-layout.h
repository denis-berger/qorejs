#pragma once

#include "tui-item.h"

// Horizontal flexbox container.
class TuiHbox : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Hbox)

    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(TuiAttached::Justify justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(TuiAttached::Align alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)

public:
    explicit TuiHbox(QObject* parent = nullptr);

    float spacing() const;
    void setSpacing(float v);
    TuiAttached::Justify justifyContent() const;
    void setJustifyContent(TuiAttached::Justify v);
    TuiAttached::Align alignItems() const;
    void setAlignItems(TuiAttached::Align v);
    float padding() const;
    void setPadding(float v);

    void componentComplete() override;

signals:
    void spacingChanged();
    void justifyContentChanged();
    void alignItemsChanged();
    void paddingChanged();

private:
    float m_spacing = 0;
    TuiAttached::Justify m_justifyContent = TuiAttached::JustifyFlexStart;
    TuiAttached::Align   m_alignItems = TuiAttached::AlignStretch;
    float m_padding = 0;
};

// Grid container — items flow left-to-right, wrapping into rows.
class TuiGrid : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Grid)

    Q_PROPERTY(int columns READ columns WRITE setColumns NOTIFY columnsChanged)
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)

public:
    explicit TuiGrid(QObject* parent = nullptr);

    int   columns() const;
    void  setColumns(int v);
    float spacing() const;
    void  setSpacing(float v);
    float padding() const;
    void  setPadding(float v);

    void componentComplete() override;
    void insertChild(int index, TuiItem* child) override;

signals:
    void columnsChanged();
    void spacingChanged();
    void paddingChanged();

private:
    void applyChildBasis();
    void applyBasisToChild(TuiItem* child);

    int   m_columns = 2;
    float m_spacing = 0;
    float m_padding = 0;
};

// Vertical flexbox container.
class TuiVbox : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Vbox)

    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(TuiAttached::Justify justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(TuiAttached::Align alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)

public:
    explicit TuiVbox(QObject* parent = nullptr);

    float spacing() const;
    void setSpacing(float v);
    TuiAttached::Justify justifyContent() const;
    void setJustifyContent(TuiAttached::Justify v);
    TuiAttached::Align alignItems() const;
    void setAlignItems(TuiAttached::Align v);
    float padding() const;
    void setPadding(float v);

    void componentComplete() override;

signals:
    void spacingChanged();
    void justifyContentChanged();
    void alignItemsChanged();
    void paddingChanged();

private:
    float m_spacing = 0;
    TuiAttached::Justify m_justifyContent = TuiAttached::JustifyFlexStart;
    TuiAttached::Align   m_alignItems = TuiAttached::AlignStretch;
    float m_padding = 0;
};

// Content switcher — shows exactly one child at a time (currentIndex).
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
    void insertChild(int index, TuiItem* child) override;

signals:
    void currentIndexChanged();
    void countChanged();

private:
    void applyDisplayStates();

    int m_currentIndex = 0;
};

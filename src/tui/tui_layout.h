#pragma once

#include "tui_item.h"

// Horizontal flexbox container.
class TuiHbox : public TuiItem {
    Q_OBJECT
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(int justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(int alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)

public:
    explicit TuiHbox(QObject* parent = nullptr);

    float spacing() const;
    void setSpacing(float v);
    int justifyContent() const;
    void setJustifyContent(int v);
    int alignItems() const;
    void setAlignItems(int v);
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
    int   m_justifyContent = 0; // YGJustifyFlexStart
    int   m_alignItems = 4;     // YGAlignStretch
    float m_padding = 0;
};

// Vertical flexbox container.
class TuiVbox : public TuiItem {
    Q_OBJECT
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(int justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(int alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)

public:
    explicit TuiVbox(QObject* parent = nullptr);

    float spacing() const;
    void setSpacing(float v);
    int justifyContent() const;
    void setJustifyContent(int v);
    int alignItems() const;
    void setAlignItems(int v);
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
    int   m_justifyContent = 0;
    int   m_alignItems = 4;
    float m_padding = 0;
};

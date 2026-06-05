#pragma once

#include "tui_item.h"

namespace tui { class CellBuffer; }

// A lean, script-drawable TuiItem.  It is the single primitive that lets
// widgets be written in QML rather than C++: it inherits paint() (which emits
// paintRequested(painter) from TuiItem) for a leaf to draw imperatively, while
// contentWidth/Height drive a Yoga measure func so text leaves self-size, and
// the flex properties let it double as a layout container (Hbox/Vbox/...).
class TuiPaintable : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Paintable)
    // Intrinsic size for a leaf (no children).  -1 = unset (sized by flex).
    Q_PROPERTY(int contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(int contentHeight READ contentHeight WRITE setContentHeight NOTIFY contentHeightChanged)
    // Flex container styling (mirrors Hbox/Vbox).  flexDirection: "row"/"column".
    Q_PROPERTY(QString flexDirection READ flexDirection WRITE setFlexDirection NOTIFY flexDirectionChanged)
    Q_PROPERTY(float spacing READ spacing WRITE setSpacing NOTIFY spacingChanged)
    Q_PROPERTY(float padding READ padding WRITE setPadding NOTIFY paddingChanged)
    Q_PROPERTY(int justifyContent READ justifyContent WRITE setJustifyContent NOTIFY justifyContentChanged)
    Q_PROPERTY(int alignItems READ alignItems WRITE setAlignItems NOTIFY alignItemsChanged)

public:
    explicit TuiPaintable(QObject* parent = nullptr);

    int  contentWidth() const;
    void setContentWidth(int v);
    int  contentHeight() const;
    void setContentHeight(int v);
    QString flexDirection() const;
    void    setFlexDirection(const QString& v);
    float spacing() const;
    void  setSpacing(float v);
    float padding() const;
    void  setPadding(float v);
    int   justifyContent() const;
    void  setJustifyContent(int v);
    int   alignItems() const;
    void  setAlignItems(int v);

    void componentComplete() override;
    void insertChild(int index, TuiItem* child) override;

signals:
    void contentWidthChanged();
    void contentHeightChanged();
    void flexDirectionChanged();
    void spacingChanged();
    void paddingChanged();
    void justifyContentChanged();
    void alignItemsChanged();

private:
    void applyFlexStyle();
    void updateMeasureFunc();

    int m_contentWidth = -1;
    int m_contentHeight = -1;
    QString m_flexDirection;        // "" = leave Yoga default (column)
    float m_spacing = 0;
    float m_padding = 0;
    int   m_justifyContent = 0;     // YGJustifyFlexStart
    int   m_alignItems = 4;         // YGAlignStretch
};

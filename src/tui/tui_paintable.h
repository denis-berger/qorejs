#pragma once

#include "tui_item.h"

namespace tui { class CellBuffer; }

// Per-paint drawing surface handed to QML via Paintable.onPaintRequested.
// Coordinates are item-local (0,0 = the item's top-left); writes are offset to
// the item's absolute screen position and clipped to its rect.  A single
// instance is reused across paints (retarget()), so handlers must not retain it
// past the signal.
class TuiPainter : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
public:
    explicit TuiPainter(QObject* parent = nullptr) : QObject(parent) {}

    void retarget(tui::CellBuffer* buf, int ox, int oy, int w, int h) {
        m_buf = buf; m_ox = ox; m_oy = oy; m_w = w; m_h = h;
    }

    // fg/bg are 0xRRGGBB ints, or -1 for the terminal default.  attrs is the
    // CellAttr bitfield (1=bold, 2=dim, 4=italic, 8=underline, 16=reverse).
    Q_INVOKABLE void text(int col, int row, const QString& s,
                          int fg = -1, int bg = -1, int attrs = 0);
    Q_INVOKABLE void cell(int col, int row, int ch,
                          int fg = -1, int bg = -1, int attrs = 0);
    Q_INVOKABLE void fill(int ch = ' ', int fg = -1, int bg = -1, int attrs = 0);
    Q_INVOKABLE int width() const { return m_w; }
    Q_INVOKABLE int height() const { return m_h; }

private:
    tui::CellBuffer* m_buf = nullptr;
    int m_ox = 0, m_oy = 0, m_w = 0, m_h = 0;
};

// A lean, script-drawable TuiItem.  It is the single primitive that lets
// widgets be written in QML rather than C++: its paint() emits
// paintRequested(painter) for a leaf to draw imperatively, while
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
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;

signals:
    void contentWidthChanged();
    void contentHeightChanged();
    void flexDirectionChanged();
    void spacingChanged();
    void paddingChanged();
    void justifyContentChanged();
    void alignItemsChanged();
    // Emitted during paint so QML can draw the item's content.  `p` is valid
    // only for the duration of the handler.
    void paintRequested(TuiPainter* p);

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
    TuiPainter m_painter;
};

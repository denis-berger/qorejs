#pragma once

#include "../tui-item.h"
#include "tui/render/cell-buffer.h"

class TuiViewport : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Viewport)

    // contentWidth / contentHeight are inherited from TuiItem (folded in from
    // the former Paintable).  Here they mean the fixed content-area size for
    // the separate content-layout pass (0 / unset => natural / viewport size).
    // The inherited self-measure func is suppressed (see updateMeasureFunc):
    // a viewport is sized by its parent, never by its content.
    Q_PROPERTY(int scrollX READ scrollX WRITE setScrollX NOTIFY scrollXChanged)
    Q_PROPERTY(int scrollY READ scrollY WRITE setScrollY NOTIFY scrollYChanged)

public:
    explicit TuiViewport(QObject* parent = nullptr);
    ~TuiViewport() override;

    YGNodeRef yogaContentNode() const override { return m_contentRoot; }

    int  scrollX() const;
    void setScrollX(int v);
    int  scrollY() const;
    void setScrollY(int v);

    bool clipsChildren() const override;
    int  contentScrollX() const override { return m_scrollX; }
    int  contentScrollY() const override { return m_scrollY; }
    void applyLayoutResults() override;
    void componentComplete() override;
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    // A viewport is sized by its flex parent, not its content: never let the
    // inherited content-size measure func attach to our own Yoga node.
    void updateMeasureFunc() override { YGNodeSetMeasureFunc(m_ygNode, nullptr); }

signals:
    void scrollXChanged();
    void scrollYChanged();

protected:
    void paintSubTree(TuiItem* item, tui::CellBuffer& buf, tui::ColorTier tier);
    void clampScroll();
    // Effective content extents: the declared contentWidth/Height when set,
    // else the natural size measured from the separate content layout pass.
    int  effContentWidth() const;
    int  effContentHeight() const;
    // The viewport's inner content area, shrunk by the content-origin inset
    // (typically 0; ScrollView overrides contentOriginX/Y for its border).
    int  viewportWidth() const  { return qMax(0, width()  - 2 * contentOriginX()); }
    int  viewportHeight() const { return qMax(0, height() - 2 * contentOriginY()); }

    YGNodeRef m_contentRoot = nullptr;
    int  m_measuredContentWidth = 0;
    int  m_measuredContentHeight = 0;
    int  m_scrollX = 0;
    int  m_scrollY = 0;
    bool m_clearPerFrame = true;
    bool m_completed = false;
    tui::CellBuffer m_contentBuffer;
};

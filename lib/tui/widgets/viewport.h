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
    // The last row is seen, as Flickable has it: a view that follows its content asks
    // for this before the content grows.
    Q_PROPERTY(bool atYEnd READ atYEnd NOTIFY atYEndChanged)

public:
    explicit TuiViewport(QObject* parent = nullptr);
    ~TuiViewport() override;

    YGNodeRef yogaContentNode() const override { return m_contentRoot; }

    int  scrollX() const;
    void setScrollX(int v);
    int  scrollY() const;
    void setScrollY(int v);
    bool atYEnd() const { return m_scrollY.now >= maxScrollY(); }

    bool clipsChildren() const override;
    int  contentScrollX() const override { return m_scrollX.now; }
    int  contentScrollY() const override { return m_scrollY.now; }
    // Border and padding stay around the content.
    int  contentOriginX() const override { return contentRect().x() - x(); }
    int  contentOriginY() const override { return contentRect().y() - y(); }
    int  contentBarColumns() const override { return m_barColumns; }
    void applyLayoutResults() override;
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    // A viewport is sized by its flex parent, not its content: never let the
    // inherited content-size measure func attach to our own Yoga node.
    void updateMeasureFunc() override { YGNodeSetMeasureFunc(m_ygNode, nullptr); }

signals:
    void scrollXChanged();
    void scrollYChanged();
    void atYEndChanged();

protected:
    int  takeGeometryChanges() override;
    void emitGeometryChanges(int changes) override;
    void reveal(const QRect& area) override;
    // Columns at the right edge that are not the content's, with content of that height.
    virtual int barColumns(int contentHeight) const { Q_UNUSED(contentHeight) return 0; }
    // Draw what is behind the children: `buf` is the window on the content.
    virtual void paintBackground(tui::CellBuffer& buf) { Q_UNUSED(buf) }

    // One of the two directions. A script may ask for more than there is: the content
    // may only get longer in the next layout.
    struct Scroll {
        int now = 0;
        int seen = 0;       // what the last change signal was about
        int wanted = -1;    // until the next frame
    };
    // Whether `now` is another one.
    static bool scrollTo(Scroll& s, int to, int max);
    int  maxScrollX() const { return qMax(0, effContentWidth() - viewportWidth()); }
    int  maxScrollY() const { return qMax(0, effContentHeight() - viewportHeight()); }
    // Effective content extents: the declared contentWidth/Height when set,
    // else the natural size measured from the separate content layout pass.
    int  effContentWidth() const;
    int  effContentHeight() const;
    int  viewportWidth() const  { return contentRect().width() - m_barColumns; }
    int  viewportHeight() const { return contentRect().height(); }

    void layoutContent();

    YGNodeRef m_contentRoot = nullptr;
    int  m_measuredContentWidth = 0;
    int  m_measuredContentHeight = 0;
    Scroll m_scrollX;
    Scroll m_scrollY;
    int   m_barColumns = 0;
    QSize m_barView;             // the size of the view, and the height of the content,
    int   m_barHeight = 0;       // for which that was worked out
    bool m_atYEndSeen = true;    // what the last atYEndChanged() was about
    tui::CellBuffer m_window;    // what is seen of the content
};

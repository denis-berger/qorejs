#pragma once

#include "../tui_item.h"
#include "tui/render/cell_buffer.h"

class TuiScrollView : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(ScrollView)
    Q_PROPERTY(int contentWidth READ contentWidth WRITE setContentWidth NOTIFY contentWidthChanged)
    Q_PROPERTY(int contentHeight READ contentHeight WRITE setContentHeight NOTIFY contentHeightChanged)
    Q_PROPERTY(int scrollX READ scrollX WRITE setScrollX NOTIFY scrollXChanged)
    Q_PROPERTY(int scrollY READ scrollY WRITE setScrollY NOTIFY scrollYChanged)
    Q_PROPERTY(bool showScrollBar READ showScrollBar WRITE setShowScrollBar NOTIFY showScrollBarChanged)

public:
    explicit TuiScrollView(QObject* parent = nullptr);
    ~TuiScrollView() override;

    YGNodeRef yogaContentNode() const override { return m_contentRoot; }

    int  contentWidth() const;
    void setContentWidth(int v);
    int  contentHeight() const;
    void setContentHeight(int v);
    int  scrollX() const;
    void setScrollX(int v);
    int  scrollY() const;
    void setScrollY(int v);
    bool showScrollBar() const;
    void setShowScrollBar(bool v);

    bool clipsChildren() const override;
    void applyAttachedProps() override;
    int  contentScrollX() const override { return m_scrollX; }
    int  contentScrollY() const override { return m_scrollY; }
    int  contentOriginX() const override { return borderInset(); }
    int  contentOriginY() const override { return borderInset(); }
    void applyLayoutResults() override;
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void contentWidthChanged();
    void contentHeightChanged();
    void scrollXChanged();
    void scrollYChanged();
    void showScrollBarChanged();

private:
    void paintSubTree(TuiItem* item, tui::CellBuffer& buf, tui::ColorTier tier);
    void clampScroll();
    // Effective content extents: the declared contentWidth/Height when set,
    // else the natural size measured from the separate content layout pass.
    int  effContentWidth() const;
    int  effContentHeight() const;
    // The viewport's inner content area, shrunk by the border ring when present.
    int  borderInset() const { return border() ? 1 : 0; }
    int  viewportWidth() const  { return qMax(0, width()  - 2 * borderInset()); }
    int  viewportHeight() const { return qMax(0, height() - 2 * borderInset()); }

    YGNodeRef m_contentRoot = nullptr;
    int  m_contentWidth = 0;
    int  m_contentHeight = 0;
    int  m_measuredContentWidth = 0;
    int  m_measuredContentHeight = 0;
    int  m_scrollX = 0;
    int  m_scrollY = 0;
    bool m_showScrollBar = true;
    tui::CellBuffer m_contentBuffer;
};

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
    int  contentScrollX() const override { return m_scrollX; }
    int  contentScrollY() const override { return m_scrollY; }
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

    int  m_contentWidth = 0;
    int  m_contentHeight = 0;
    int  m_scrollX = 0;
    int  m_scrollY = 0;
    bool m_showScrollBar = true;
    tui::CellBuffer m_contentBuffer;
};

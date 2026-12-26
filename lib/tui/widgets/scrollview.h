#pragma once

#include "viewport.h"
#include "tui/input/key.h"

class TuiScrollView : public TuiViewport {
    Q_OBJECT
    QML_NAMED_ELEMENT(ScrollView)

    Q_PROPERTY(bool showScrollBar READ showScrollBar WRITE setShowScrollBar NOTIFY showScrollBarChanged)

public:
    explicit TuiScrollView(QObject* parent = nullptr);
    ~TuiScrollView() override;

    bool showScrollBar() const;
    void setShowScrollBar(bool v);

    int  contentOriginX() const override { return borderInset(); }
    int  contentOriginY() const override { return borderInset(); }
    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(const tui::KeyEvent& e) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void showScrollBarChanged();

protected:
    // Like ScrollView in a real toolkit: with no size or flex hint at all it fills
    // its parent instead of collapsing to 0 — its content is laid out separately
    // and never sizes the viewport.
    bool fillsByDefault() const override { return true; }

private:
    int  borderInset() const { return border() ? 1 : 0; }

    bool m_showScrollBar = true;
};

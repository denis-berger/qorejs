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

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(const tui::KeyEvent& e) override;
    void wheelEvent(TuiMouseEvent* event) override;

signals:
    void showScrollBarChanged();

protected:
    // Without a size or a flex hint it would be 0 cells large, as the content does not size it.
    bool fillsByDefault() const override { return true; }
    int  barColumns(int contentHeight) const override;

private:
    bool m_showScrollBar = true;
};

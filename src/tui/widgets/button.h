#pragma once

#include "../tui-item.h"

class TuiButtonAppearance;  // C++ default appearance (defined in button.cpp)

// Canonical HOST for the Model-B appearance-delegate pattern.  Owns state
// (text/fg/bg) and behavior (clicked/keyEvent/mousePress); never replaced,
// so author bindings/handlers stay faithful.  When a skin is in scope or the
// widget has author children, an internal appearance child (paint + measure)
// is created at componentComplete — the skin's Component or the C++ default
// TuiButtonAppearance.  Otherwise the fast path (inline paint + measure func)
// is used, byte-identical to the pre-skin era.
class TuiButton : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Button)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiButton(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;

signals:
    void textChanged();
    void fgChanged();
    void bgChanged();
    void clicked();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Button"); }
    TuiItem* createDefaultAppearance() override;

private:
    QString  m_text;
    int      m_fg = -1;
    int      m_bg = -1;
};

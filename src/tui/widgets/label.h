#pragma once

#include "../tui_item.h"

class TuiLabelAppearance;  // C++ default appearance (defined in label.cpp)

// Model-B canonical host for Label.  Fast path (no skin, no children): inline
// measure + paint, zero overhead.  Delegate path: internal appearance child.
class TuiLabel : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Label)
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiLabel(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;

signals:
    void textChanged();
    void fgChanged();
    void bgChanged();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Label"); }
    TuiItem* createDefaultAppearance() override;

private:
    QString  m_text;
    int      m_fg = -1;   // -1 = terminal default
    int      m_bg = -1;
};

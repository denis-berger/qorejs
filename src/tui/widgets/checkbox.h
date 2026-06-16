#pragma once

#include "../tui_item.h"

class TuiCheckboxAppearance;  // C++ default appearance (defined in checkbox.cpp)

// Model-B canonical host for Checkbox.
class TuiCheckbox : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Checkbox)

    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(bool checked READ checked WRITE setChecked NOTIFY checkedChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)

public:
    explicit TuiCheckbox(QObject* parent = nullptr);

    QString text() const;
    void    setText(const QString& v);
    bool    checked() const;
    void    setChecked(bool v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;
    bool keyEvent(int key, const QString& text) override;
    void mousePressEvent(TuiMouseEvent* event) override;

signals:
    void textChanged();
    void checkedChanged();
    void fgChanged();
    void bgChanged();
    void toggled();

protected:
    QString  skinRoleName() const override { return QStringLiteral("Checkbox"); }
    TuiItem* createDefaultAppearance() override;

private:
    void toggle();

    QString  m_text;
    bool     m_checked = false;
    int      m_fg = -1;
    int      m_bg = -1;
};

#pragma once

#include "abstract-button.h"

// [x] text, to switch on and off.
class TuiCheckbox : public TuiAbstractButton {
    Q_OBJECT
    QML_NAMED_ELEMENT(Checkbox)

    Q_PROPERTY(bool checked READ checked WRITE setChecked NOTIFY checkedChanged)

public:
    using TuiAbstractButton::TuiAbstractButton;

    bool checked() const { return m_checked; }
    void setChecked(bool v);

signals:
    void checkedChanged();
    void toggled();

protected:
    QString skinRoleName() const override { return QStringLiteral("Checkbox"); }
    void    drawLook(TuiPainter* p) override;
    void    activate() override;

private:
    bool m_checked = false;
};

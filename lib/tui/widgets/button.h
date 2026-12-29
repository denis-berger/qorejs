#pragma once

#include "abstract-button.h"

// [ text ], to press.
class TuiButton : public TuiAbstractButton {
    Q_OBJECT
    QML_NAMED_ELEMENT(Button)

public:
    using TuiAbstractButton::TuiAbstractButton;

signals:
    void clicked();

protected:
    QString skinRoleName() const override { return QStringLiteral("Button"); }
    void    drawLook(TuiPainter* p) override;
    void    activate() override { emit clicked(); }
};

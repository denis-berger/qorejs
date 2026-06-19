#pragma once

#include "tui-screen-base.h"

class TuiScreen : public TuiScreenBase {
    Q_OBJECT
    QML_NAMED_ELEMENT(Screen)

public:
    explicit TuiScreen(QObject* parent = nullptr);

    void componentComplete() override;

protected:
    void doRender() override;
};

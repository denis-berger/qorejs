#include "register_tui.h"

#include "tui_screen.h"

#include <QtQml>

void registerTuiModule() {
    qmlRegisterType<TuiScreen>("Tui", 1, 0, "Screen");
}

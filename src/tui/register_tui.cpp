#include "register_tui.h"

#include "tui_render.h"
#include "tui_screen.h"

#include <QQmlEngine>
#include <QtQml>

void registerTuiModule() {
    qmlRegisterType<TuiScreen>("Tui", 1, 0, "Screen");
    qmlRegisterSingletonType<TuiRender>("Tui", 1, 0, "Render",
        [](QQmlEngine* engine, QJSEngine*) -> QObject* {
            return new TuiRender(engine);
        });
}

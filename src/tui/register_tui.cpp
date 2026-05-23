#include "register_tui.h"

#include "tui_attached.h"
#include "tui_item.h"
#include "tui_layout.h"
#include "tui_render.h"
#include "tui_screen.h"
#include "widgets/label.h"

#include <QQmlEngine>
#include <QtQml>

void registerTuiModule() {
    qmlRegisterType<TuiItem>("Tui", 1, 0, "Item");
    qmlRegisterType<TuiScreen>("Tui", 1, 0, "Screen");
    qmlRegisterType<TuiLabel>("Tui", 1, 0, "Label");
    qmlRegisterType<TuiHbox>("Tui", 1, 0, "Hbox");
    qmlRegisterType<TuiVbox>("Tui", 1, 0, "Vbox");
    qmlRegisterUncreatableType<TuiAttached>("Tui", 1, 0, "Tui",
        "Tui is an attached property provider");
    qmlRegisterSingletonType<TuiRender>("Tui", 1, 0, "Render",
        [](QQmlEngine* engine, QJSEngine*) -> QObject* {
            return new TuiRender(engine);
        });
}

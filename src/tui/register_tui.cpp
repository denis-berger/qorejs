#include "register_tui.h"

#include "input/tui_keys.h"
#include "tui_attached.h"
#include "tui_item.h"
#include "tui_layout.h"
#include "tui_repeater.h"
#include "tui_render.h"
#include "tui_screen.h"
#include "tui_inline_region.h"
#include "widgets/label.h"
#include "widgets/button.h"
#include "widgets/input.h"
#include "widgets/progress.h"
#include "widgets/list.h"
#include "widgets/spinner.h"
#include "widgets/table.h"
#include "widgets/scrollview.h"
#include "widgets/canvas.h"
#include "widgets/checkbox.h"
#include "widgets/textedit.h"

#include "qt_bindings/js_dbus_interface.h"
#include "qt_bindings/js_file_system_watcher.h"
#include "qt_bindings/js_gpio_chip.h"
#include "qt_bindings/js_network_access_manager.h"
#include "qt_bindings/js_process.h"
#include "qt_bindings/js_tcp_server.h"
#include "qt_bindings/js_tcp_socket.h"
#include "qt_bindings/js_udp_socket.h"

#include <QQmlEngine>
#include <QtQml>

void registerTuiModule() {
    // TUI visual types
    qmlRegisterType<TuiItem>("Tui", 1, 0, "Item");
    qmlRegisterType<TuiScreen>("Tui", 1, 0, "Screen");
    qmlRegisterType<TuiInlineRegion>("Tui", 1, 0, "InlineRegion");
    qmlRegisterType<TuiLabel>("Tui", 1, 0, "Label");
    qmlRegisterType<TuiButton>("Tui", 1, 0, "Button");
    qmlRegisterType<TuiInput>("Tui", 1, 0, "Input");
    qmlRegisterType<TuiProgress>("Tui", 1, 0, "Progress");
    qmlRegisterType<TuiList>("Tui", 1, 0, "List");
    qmlRegisterType<TuiSpinner>("Tui", 1, 0, "Spinner");
    qmlRegisterType<TuiTable>("Tui", 1, 0, "Table");
    qmlRegisterType<TuiScrollView>("Tui", 1, 0, "ScrollView");
    qmlRegisterType<TuiCanvas>("Tui", 1, 0, "Canvas");
    qmlRegisterType<TuiCheckbox>("Tui", 1, 0, "Checkbox");
    qmlRegisterType<TuiTextEdit>("Tui", 1, 0, "TextEdit");
    qmlRegisterType<TuiHbox>("Tui", 1, 0, "Hbox");
    qmlRegisterType<TuiGrid>("Tui", 1, 0, "Grid");
    qmlRegisterType<TuiVbox>("Tui", 1, 0, "Vbox");
    qmlRegisterType<TuiStack>("Tui", 1, 0, "Stack");
    qmlRegisterType<TuiRepeater>("Tui", 1, 0, "Repeater");
    qmlRegisterSingletonType<TuiKeys>("Tui", 1, 0, "Key",
        [](QQmlEngine*, QJSEngine*) -> QObject* {
            return new TuiKeys;
        });
    qmlRegisterSingletonType<TuiKeys>("Tui", 1, 0, "Mod",
        [](QQmlEngine*, QJSEngine*) -> QObject* {
            return new TuiKeys;
        });
    qmlRegisterUncreatableType<TuiAttached>("Tui", 1, 0, "Tui",
        "Tui is an attached property provider");
    qmlRegisterSingletonType<TuiRender>("Tui", 1, 0, "Render",
        [](QQmlEngine* engine, QJSEngine*) -> QObject* {
            return new TuiRender(engine);
        });

    // Qt async bindings — usable declaratively inside TUI components.
    // QML naming drops the Q prefix (TcpSocket, not QTcpSocket).
    qmlRegisterType<JsProcess>("Tui", 1, 0, "Process");
    qmlRegisterType<JsTcpServer>("Tui", 1, 0, "TcpServer");
    qmlRegisterType<JsTcpSocket>("Tui", 1, 0, "TcpSocket");
    qmlRegisterType<JsUdpSocket>("Tui", 1, 0, "UdpSocket");
    qmlRegisterType<JsFileSystemWatcher>("Tui", 1, 0, "FileSystemWatcher");
    qmlRegisterType<JsNetworkAccessManager>("Tui", 1, 0, "NetworkAccessManager");
    qmlRegisterType<JsDBusInterface>("Tui", 1, 0, "DBusInterface");
    qmlRegisterType<JsGpioChip>("Tui", 1, 0, "GpioChip");
}

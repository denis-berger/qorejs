#include "register_qml_bindings.h"

#include "js_dbus_interface.h"
#include "js_file_system_watcher.h"
#include "js_gpio_chip.h"
#include "js_network_access_manager.h"
#include "js_process.h"
#include "js_tcp_server.h"
#include "js_tcp_socket.h"
#include "js_udp_socket.h"

#include <QtQml>

void registerQmlBindings() {
    // QML naming drops the Q prefix (TcpSocket, not QTcpSocket), matching the
    // JS-global wrapper names and QtQuick's convention.
    qmlRegisterType<JsProcess>("Qore", 1, 0, "Process");
    qmlRegisterType<JsTcpServer>("Qore", 1, 0, "TcpServer");
    qmlRegisterType<JsTcpSocket>("Qore", 1, 0, "TcpSocket");
    qmlRegisterType<JsUdpSocket>("Qore", 1, 0, "UdpSocket");
    qmlRegisterType<JsFileSystemWatcher>("Qore", 1, 0, "FileSystemWatcher");
    qmlRegisterType<JsNetworkAccessManager>("Qore", 1, 0, "NetworkAccessManager");
    qmlRegisterType<JsDBusInterface>("Qore", 1, 0, "DBusInterface");
    qmlRegisterType<JsGpioChip>("Qore", 1, 0, "GpioChip");
}

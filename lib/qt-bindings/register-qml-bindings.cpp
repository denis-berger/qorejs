#include "register-qml-bindings.h"

#include "js-dbus-interface.h"
#include "js-file-system-watcher.h"
#include "js-network-access-manager.h"
#include "js-process.h"
#include "js-tcp-server.h"
#include "js-tcp-socket.h"
#include "js-udp-socket.h"

#include <QtQml>

void registerQmlBindings()
{
    // QML naming drops the Q prefix (TcpSocket, not QTcpSocket), matching the
    // JS-global wrapper names and QtQuick's convention.
    qmlRegisterType<JsProcess>("Qore", 1, 0, "Process");
    qmlRegisterType<JsTcpServer>("Qore", 1, 0, "TcpServer");
    qmlRegisterType<JsTcpSocket>("Qore", 1, 0, "TcpSocket");
    qmlRegisterType<JsUdpSocket>("Qore", 1, 0, "UdpSocket");
    qmlRegisterType<JsFileSystemWatcher>("Qore", 1, 0, "FileSystemWatcher");
    qmlRegisterType<JsNetworkAccessManager>("Qore", 1, 0, "NetworkAccessManager");
    qmlRegisterType<JsDBusInterface>("Qore", 1, 0, "DBusInterface");
}

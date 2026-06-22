#include "register-qml-bindings.h"

#include "js-file-system-watcher.h"
#include "js-process.h"

#include <QtQml>

void registerQmlBindings()
{
    // QML naming drops the Q prefix (Process, not QProcess), matching the
    // JS-global wrapper names and QtQuick's convention.
    //
    // Only the QtCore async types stay host-registered here. The Network / Sql
    // / DBus declarative types (TcpSocket, NetworkAccessManager, DBusInterface,
    // ...) moved into dlopen'd Qore.* QML plugins (`import Qore.Network`, etc.)
    // built by qt_add_qml_module under lib/qt-bindings/{network,sql,dbus}.
    qmlRegisterType<JsProcess>("Qore", 1, 0, "Process");
    qmlRegisterType<JsFileSystemWatcher>("Qore", 1, 0, "FileSystemWatcher");
}

#include "register-qml-bindings.h"

#include "js-file-system-watcher.h"
#ifndef Q_OS_WASM
#include "js-process.h"
#endif

#include <QtQml>

void registerQmlBindings()
{
    // qmlRegisterType is process-global, not per-engine, so registering once is
    // enough — and registering twice (e.g. an embed wiring several engines on
    // one thread via installRuntimeOn) warns "Cannot install element ... into
    // protected module 'Qore'". Guard to a single registration per process.
    static bool s_registered = false;
    if (s_registered)
        return;
    s_registered = true;

    // QML naming drops the Q prefix (Process, not QProcess), matching the
    // JS-global wrapper names and QtQuick's convention.
    //
    // Only the QtCore async types stay host-registered here. The Network / Sql
    // / DBus declarative types (TcpSocket, NetworkAccessManager, DBusInterface,
    // ...) moved into dlopen'd Qore.* QML plugins (`import Qore.Network`, etc.)
    // built by qt_add_qml_module under lib/qt-bindings/{network,sql,dbus}.
#ifndef Q_OS_WASM
    qmlRegisterType<JsProcess>("Qore", 1, 0, "Process");
#endif
    qmlRegisterType<JsFileSystemWatcher>("Qore", 1, 0, "FileSystemWatcher");
}

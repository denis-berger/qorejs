#include "register-qml-bindings.h"

#include "js-file-system-watcher.h"
#ifndef Q_OS_WASM
#include "js-process.h"
#endif

#include <QtQml>

void registerQmlBindings()
{
    // Once per process, not per engine: a second time Qt warns.
    static bool s_registered = false;
    if (s_registered)
        return;
    s_registered = true;

#ifndef Q_OS_WASM
    qmlRegisterType<JsProcess>("Qore", 1, 0, "Process");
#endif
    qmlRegisterType<JsFileSystemWatcher>("Qore", 1, 0, "FileSystemWatcher");
}

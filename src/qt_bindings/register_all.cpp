#include "register_all.h"

#include "js_file.h"
#include "js_io_device.h"
#include "js_process.h"

#include <QQmlEngine>

// NOTE: newQMetaObject only surfaces enums declared on that class's own
// metaobject. For wrappers whose useful enums live on a Qt base class
// (QIODevice::OpenModeFlag, QProcess::ExitStatus, ...), mirror the enum
// values into a fresh Q_ENUM on the wrapper.
void registerQtBindings(QQmlEngine& engine) {
    auto g = engine.globalObject();
    g.setProperty("QIODevice", engine.newQMetaObject(&JsIoDevice::staticMetaObject));
    g.setProperty("QFile",     engine.newQMetaObject(&JsFile::staticMetaObject));
    g.setProperty("QProcess",  engine.newQMetaObject(&JsProcess::staticMetaObject));
}

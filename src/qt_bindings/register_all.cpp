#include "register_all.h"

#include "js_dir.h"
#include "js_file.h"
#include "js_file_info.h"
#include "js_file_system_watcher.h"
#include "js_io_device.h"
#include "js_process.h"
#include "js_sys_info.h"
#include "js_timer.h"
#include "js_url.h"
#include "js_date_time.h"
#include "js_regular_expression.h"

#include <QQmlEngine>

// NOTE: newQMetaObject only surfaces enums declared on that class's own
// metaobject. For wrappers whose useful enums live on a Qt base class
// (QIODevice::OpenModeFlag, QProcess::ExitStatus, ...), mirror the enum
// values into a fresh Q_ENUM on the wrapper.
void registerQtBindings(QQmlEngine& engine) {
    auto g = engine.globalObject();
    g.setProperty("QIODevice",           engine.newQMetaObject(&JsIoDevice::staticMetaObject));
    g.setProperty("QFile",               engine.newQMetaObject(&JsFile::staticMetaObject));
    g.setProperty("QProcess",            engine.newQMetaObject(&JsProcess::staticMetaObject));
    g.setProperty("QDir",                engine.newQMetaObject(&JsDir::staticMetaObject));
    g.setProperty("QFileInfo",           engine.newQMetaObject(&JsFileInfo::staticMetaObject));
    g.setProperty("QFileSystemWatcher",  engine.newQMetaObject(&JsFileSystemWatcher::staticMetaObject));
    g.setProperty("QSysInfo",            engine.newQObject(new JsSysInfo()));
    g.setProperty("QTimer",              engine.newQMetaObject(&JsTimer::staticMetaObject));
    g.setProperty("QUrl",               engine.newQMetaObject(&JsUrl::staticMetaObject));
    g.setProperty("QDateTime",          engine.newQMetaObject(&JsDateTime::staticMetaObject));
    g.setProperty("QRegularExpression", engine.newQMetaObject(&JsRegularExpression::staticMetaObject));
}

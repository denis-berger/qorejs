#include "register_all.h"

#include "js_date_time.h"
#include "js_dbus_interface.h"
#include "js_dir.h"
#include "js_file.h"
#include "js_file_info.h"
#include "js_file_system_watcher.h"
#include "js_gpio_chip.h"
#include "js_gpio_line.h"
#include "js_io_device.h"
#include "js_network_access_manager.h"
#include "js_network_reply.h"
#include "js_network_request.h"
#include "js_process.h"
#include "js_regular_expression.h"
#include "js_sys_info.h"
#include "js_tcp_socket.h"
#include "js_timer.h"
#include "js_udp_socket.h"
#include "js_url.h"

#include <QQmlEngine>

// NOTE: newQMetaObject only surfaces enums declared on that class's own
// metaobject. For wrappers whose useful enums live on a Qt base class
// (QIODevice::OpenModeFlag, QProcess::ExitStatus, ...), mirror the enum
// values into a fresh Q_ENUM on the wrapper.
void registerQtBindings(QQmlEngine& engine, EventTracker& tracker) {
    // Wire wrappers that hold async lifecycle to the tracker so a script
    // using `new QTimer()` or `new QFileSystemWatcher()` doesn't auto-quit
    // before the work completes.
    JsTimer::setTracker(&tracker);
    JsFileSystemWatcher::setTracker(&tracker);
    JsTcpSocket::setTracker(&tracker);
    JsUdpSocket::setTracker(&tracker);
    JsNetworkAccessManager::setTracker(&tracker);
    JsNetworkAccessManager::setEngine(&engine);
    JsDBusInterface::setTracker(&tracker);
    JsDBusInterface::setEngine(&engine);
    JsGpioChip::setTracker(&tracker);

    auto g = engine.globalObject();
    g.setProperty("QIODevice",           engine.newQMetaObject(&JsIoDevice::staticMetaObject));
    g.setProperty("QFile",               engine.newQMetaObject(&JsFile::staticMetaObject));
    g.setProperty("QProcess",            engine.newQMetaObject(&JsProcess::staticMetaObject));
    g.setProperty("QDir",                engine.newQMetaObject(&JsDir::staticMetaObject));
    g.setProperty("QFileInfo",           engine.newQMetaObject(&JsFileInfo::staticMetaObject));
    g.setProperty("QFileSystemWatcher",  engine.newQMetaObject(&JsFileSystemWatcher::staticMetaObject));
    auto* sysInfo = new JsSysInfo(&engine);
    QQmlEngine::setObjectOwnership(sysInfo, QQmlEngine::CppOwnership);
    g.setProperty("QSysInfo",            engine.newQObject(sysInfo));
    g.setProperty("QTimer",              engine.newQMetaObject(&JsTimer::staticMetaObject));
    g.setProperty("QUrl",               engine.newQMetaObject(&JsUrl::staticMetaObject));
    g.setProperty("QDateTime",          engine.newQMetaObject(&JsDateTime::staticMetaObject));
    g.setProperty("QRegularExpression", engine.newQMetaObject(&JsRegularExpression::staticMetaObject));
    g.setProperty("QTcpSocket",          engine.newQMetaObject(&JsTcpSocket::staticMetaObject));
    g.setProperty("QUdpSocket",          engine.newQMetaObject(&JsUdpSocket::staticMetaObject));
    g.setProperty("QNetworkRequest",     engine.newQMetaObject(&JsNetworkRequest::staticMetaObject));
    g.setProperty("QNetworkReply",       engine.newQMetaObject(&JsNetworkReply::staticMetaObject));
    g.setProperty("QNetworkAccessManager",
                  engine.newQMetaObject(&JsNetworkAccessManager::staticMetaObject));
    g.setProperty("QDBusInterface",
                  engine.newQMetaObject(&JsDBusInterface::staticMetaObject));
    g.setProperty("GpioChip",
                  engine.newQMetaObject(&JsGpioChip::staticMetaObject));
    g.setProperty("GpioLine",
                  engine.newQMetaObject(&JsGpioLine::staticMetaObject));
}

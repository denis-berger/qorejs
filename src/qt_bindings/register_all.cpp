#include "register_all.h"

#include "js_cryptographic_hash.h"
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
#include "js_save_file.h"
#include "js_settings.h"
#include "js_sql_database.h"
#include "js_sql_query.h"
#include "js_standard_paths.h"
#include "js_storage_info.h"
#include "js_sys_info.h"
#include "js_tcp_server.h"
#include "js_tcp_socket.h"
#include "js_temporary_dir.h"
#include "js_temporary_file.h"
#include "js_text_stream.h"
#include "js_timer.h"
#include "js_udp_socket.h"
#include "tui/input/tui_keys.h"
#include "js_url.h"
#include "worker.h"

#include <QMetaEnum>
#include <QQmlEngine>
#include <QSqlDatabase>
#include <QStringList>

// NOTE: newQMetaObject only surfaces enums declared on that class's own
// metaobject. For wrappers whose useful enums live on a Qt base class
// (QIODevice::OpenModeFlag, QProcess::ExitStatus, ...), mirror the enum
// values into a fresh Q_ENUM on the wrapper.

// Copy all Q_ENUM values from a class metaobject onto an existing JS object.
// Used for singletons registered via newQObject(), which don't surface enums
// automatically the way newQMetaObject() does.
// Tiny helper exposed as a JS singleton so the QSqlDatabase static shims
// (drivers, isDriverAvailable) can call into Qt. V4's static-Q_INVOKABLE
// dispatch through newQMetaObject() is unreliable, so we install JS-side
// shims that go through this helper instead (same pattern as
// QCryptographicHash.hash). QStringList is copied into a real JS Array
// to sidestep V4 quirk #10 (Array.isArray returns false on QStringList).
class SqlStaticHelper : public QObject {
    Q_OBJECT
public:
    explicit SqlStaticHelper(QObject* parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE QStringList driverList() const { return QSqlDatabase::drivers(); }
    Q_INVOKABLE bool isDriverAvailable(const QString& name) const {
        return QSqlDatabase::isDriverAvailable(name);
    }
};

static void copyEnumsToJsValue(QJSValue& obj, const QMetaObject* mo) {
    for (int i = 0; i < mo->enumeratorCount(); ++i) {
        QMetaEnum e = mo->enumerator(i);
        for (int k = 0; k < e.keyCount(); ++k)
            obj.setProperty(e.key(k), e.value(k));
    }
}

void registerQtBindings(QQmlEngine& engine, EventTracker& tracker) {
    // Wire wrappers that hold async lifecycle to the tracker so a script
    // using `new QTimer()` or `new QFileSystemWatcher()` doesn't auto-quit
    // before the work completes.
    JsTimer::setTracker(&tracker);
    JsFileSystemWatcher::setTracker(&tracker);
    JsTcpServer::setTracker(&tracker);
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
    g.setProperty("QTcpServer",          engine.newQMetaObject(&JsTcpServer::staticMetaObject));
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

    // v0.4 bindings
    g.setProperty("QSettings",          engine.newQMetaObject(&JsSettings::staticMetaObject));
    g.setProperty("QTextStream",        engine.newQMetaObject(&JsTextStream::staticMetaObject));
    g.setProperty("QCryptographicHash", engine.newQMetaObject(&JsCryptographicHash::staticMetaObject));
    g.setProperty("QTemporaryFile",     engine.newQMetaObject(&JsTemporaryFile::staticMetaObject));
    g.setProperty("QTemporaryDir",      engine.newQMetaObject(&JsTemporaryDir::staticMetaObject));
    g.setProperty("QStorageInfo",       engine.newQMetaObject(&JsStorageInfo::staticMetaObject));
    g.setProperty("QSaveFile",          engine.newQMetaObject(&JsSaveFile::staticMetaObject));

    // v0.5: Worker — needs the engine's tracker so it can keep the host
    // event loop alive while running.
    JsWorker::s_tracker = &tracker;
    g.setProperty("Worker", engine.newQMetaObject(&JsWorker::staticMetaObject));

    // TUI key/modifier enums — exposed as global Key.* and Mod.* so they're
    // available in both JS and QML modes (V4 doesn't surface Q_ENUMs through
    // QML type registration).
    g.setProperty("Key", engine.newQMetaObject(&TuiKeys::staticMetaObject));
    g.setProperty("Mod", engine.newQMetaObject(&TuiKeys::staticMetaObject));

    // QStandardPaths: singleton (for method calls) + manual enum copy (because
    // newQObject() doesn't surface Q_ENUMs automatically like newQMetaObject()).
    auto* sp = new JsStandardPaths(&engine);
    QQmlEngine::setObjectOwnership(sp, QQmlEngine::CppOwnership);
    QJSValue spVal = engine.newQObject(sp);
    copyEnumsToJsValue(spVal, &JsStandardPaths::staticMetaObject);
    g.setProperty("QStandardPaths", spVal);

    // Install one-shot hash helpers on the QCryptographicHash constructor
    // value; V4 does not dispatch Q_INVOKABLE static methods via newQMetaObject.
    engine.evaluate(
        "QCryptographicHash.hash = function(data, algo) {"
        "  var h = new QCryptographicHash(algo);"
        "  h.addData(data);"
        "  return h.result();"
        "};"
        "QCryptographicHash.hashHex = function(data, algo) {"
        "  var h = new QCryptographicHash(algo);"
        "  h.addData(data);"
        "  return h.resultHex();"
        "};"
    );

    // QtSql bindings (v0.6).
    g.setProperty("QSqlDatabase", engine.newQMetaObject(&JsSqlDatabase::staticMetaObject));
    g.setProperty("QSqlQuery",    engine.newQMetaObject(&JsSqlQuery::staticMetaObject));

    auto* sqlHelper = new SqlStaticHelper(&engine);
    QQmlEngine::setObjectOwnership(sqlHelper, QQmlEngine::CppOwnership);
    g.setProperty("__dosjs_sql", engine.newQObject(sqlHelper));

    // Static-like helpers on the QSqlDatabase constructor object. V4's
    // static-Q_INVOKABLE dispatch via newQMetaObject() is unreliable; install
    // JS shims (same pattern as QCryptographicHash.hash).
    engine.evaluate(
        "QSqlDatabase.addDatabase = function(driver, name) {"
        "  return name === undefined ? new QSqlDatabase(driver)"
        "                            : new QSqlDatabase(driver, name);"
        "};"
        "QSqlDatabase.drivers = function() {"
        "  var qs = __dosjs_sql.driverList();"
        "  var out = [];"
        "  for (var i = 0; i < qs.length; i++) out.push(qs[i]);"
        "  return out;"
        "};"
        "QSqlDatabase.isDriverAvailable = function(name) {"
        "  return __dosjs_sql.isDriverAvailable(name);"
        "};"
    );
}

#include "register_all.moc"

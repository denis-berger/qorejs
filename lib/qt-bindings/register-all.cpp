#include "register-all.h"

#include "js-cryptographic-hash.h"
#include "js-date-time.h"
#include "js-dbus-interface.h"
#include "js-dir.h"
#include "js-file.h"
#include "js-file-info.h"
#include "js-file-system-watcher.h"
#include "js-host-info.h"
#include "js-io-device.h"
#include "js-keys.h"
#include "js-network-access-manager.h"
#include "js-network-interface.h"
#include "js-network-reply.h"
#include "js-network-request.h"
#include "js-process.h"
#include "js-regular-expression.h"
#include "js-save-file.h"
#include "js-settings.h"
#include "js-sql-database.h"
#include "js-sql-query.h"
#include "js-standard-paths.h"
#include "js-storage-info.h"
#include "js-sys-info.h"
#include "js-tcp-server.h"
#include "js-tcp-socket.h"
#include "js-temporary-dir.h"
#include "js-temporary-file.h"
#include "js-text-stream.h"
#include "js-timer.h"
#include "js-udp-socket.h"
#include "js-url.h"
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
    explicit SqlStaticHelper(QObject* parent = nullptr)
        : QObject(parent) {}

    Q_INVOKABLE QStringList driverList() const { return QSqlDatabase::drivers(); }
    Q_INVOKABLE bool isDriverAvailable(const QString& name) const {
        return QSqlDatabase::isDriverAvailable(name);
    }
};

// -----------------------------------------------------------------------------

static void copyEnumsToJsValue(QJSValue& obj, const QMetaObject* mo)
{
    for (int i = 0; i < mo->enumeratorCount(); ++i) {
        QMetaEnum e = mo->enumerator(i);
        for (int k = 0; k < e.keyCount(); ++k)
            obj.setProperty(e.key(k), e.value(k));
    }
}

// -----------------------------------------------------------------------------

void registerQtBindings(QQmlEngine& engine, EventTracker& tracker)
{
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
    JsHostInfo::setTracker(&tracker);
    JsHostInfo::setEngine(&engine);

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

    g.setProperty("QSettings",          engine.newQMetaObject(&JsSettings::staticMetaObject));
    g.setProperty("QTextStream",        engine.newQMetaObject(&JsTextStream::staticMetaObject));
    g.setProperty("QCryptographicHash", engine.newQMetaObject(&JsCryptographicHash::staticMetaObject));
    g.setProperty("QTemporaryFile",     engine.newQMetaObject(&JsTemporaryFile::staticMetaObject));
    g.setProperty("QTemporaryDir",      engine.newQMetaObject(&JsTemporaryDir::staticMetaObject));
    g.setProperty("QStorageInfo",       engine.newQMetaObject(&JsStorageInfo::staticMetaObject));
    g.setProperty("QSaveFile",          engine.newQMetaObject(&JsSaveFile::staticMetaObject));

    // Worker — needs the engine's tracker so it can keep the host
    // event loop alive while running.
    JsWorker::s_tracker = &tracker;
    g.setProperty("Worker", engine.newQMetaObject(&JsWorker::staticMetaObject));

    // TUI key/modifier enums — exposed as global Key.* and Mod.* so they're
    // available in both JS and QML modes (V4 doesn't surface Q_ENUMs through
    // QML type registration).
    g.setProperty("Key", engine.newQMetaObject(&JsKeys::staticMetaObject));
    g.setProperty("Mod", engine.newQMetaObject(&JsKeys::staticMetaObject));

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

    // QNetworkInterface: static-utility singleton (sync, local-only).
    auto* netIface = new JsNetworkInterface(&engine);
    QQmlEngine::setObjectOwnership(netIface, QQmlEngine::CppOwnership);
    g.setProperty("QNetworkInterface", engine.newQObject(netIface));

    // QHostInfo: async DNS. Register the C++ helper under a hidden name, then
    // expose QHostInfo as a plain object whose lookup/reverse return real
    // Promises (V4 won't dispatch static Q_INVOKABLEs via newQMetaObject; same
    // shim pattern as QCryptographicHash.hash / QSqlDatabase.addDatabase). The
    // sync name lookups forward straight through.
    auto* hostInfo = new JsHostInfo(&engine);
    QQmlEngine::setObjectOwnership(hostInfo, QQmlEngine::CppOwnership);
    g.setProperty("QHostInfo", engine.newObject());
    g.setProperty("__qorejs_hostinfo", engine.newQObject(hostInfo));
    engine.evaluate(
        "QHostInfo.lookup = function(name) {"
        "  return new Promise(function(res, rej) {"
        "    __qorejs_hostinfo.lookup(name, res, rej);"
        "  });"
        "};"
        "QHostInfo.reverse = function(addr) {"
        "  return new Promise(function(res, rej) {"
        "    __qorejs_hostinfo.reverse(addr, res, rej);"
        "  });"
        "};"
        "QHostInfo.localHostName = function() {"
        "  return __qorejs_hostinfo.localHostName();"
        "};"
        "QHostInfo.localDomainName = function() {"
        "  return __qorejs_hostinfo.localDomainName();"
        "};"
    );

    // QtSql bindings.
    g.setProperty("QSqlDatabase", engine.newQMetaObject(&JsSqlDatabase::staticMetaObject));
    g.setProperty("QSqlQuery",    engine.newQMetaObject(&JsSqlQuery::staticMetaObject));

    auto* sqlHelper = new SqlStaticHelper(&engine);
    QQmlEngine::setObjectOwnership(sqlHelper, QQmlEngine::CppOwnership);
    g.setProperty("__qorejs_sql", engine.newQObject(sqlHelper));

    // Static-like helpers on the QSqlDatabase constructor object. V4's
    // static-Q_INVOKABLE dispatch via newQMetaObject() is unreliable; install
    // JS shims (same pattern as QCryptographicHash.hash).
    engine.evaluate(
        "QSqlDatabase.addDatabase = function(driver, name) {"
        "  return name === undefined ? new QSqlDatabase(driver)"
        "                            : new QSqlDatabase(driver, name);"
        "};"
        "QSqlDatabase.drivers = function() {"
        "  var qs = __qorejs_sql.driverList();"
        "  var out = [];"
        "  for (var i = 0; i < qs.length; i++) out.push(qs[i]);"
        "  return out;"
        "};"
        "QSqlDatabase.isDriverAvailable = function(name) {"
        "  return __qorejs_sql.isDriverAvailable(name);"
        "};"
    );
}

#include "register-all.moc"

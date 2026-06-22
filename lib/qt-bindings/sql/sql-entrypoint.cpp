#include "js-sql-database.h"
#include "js-sql-query.h"

#include <QJSValue>
#include <QObject>
#include <QQmlEngine>
#include <QSqlDatabase>
#include <QStringList>

class EventTracker;

// Tiny helper exposed as a hidden JS object so the QSqlDatabase static shims
// (drivers, isDriverAvailable) can call into Qt. V4's static-Q_INVOKABLE
// dispatch through newQMetaObject() is unreliable, so we install JS-side shims
// that go through this helper instead (same pattern as QCryptographicHash.hash).
// QStringList is copied into a real JS Array to sidestep V4 quirk #10.
class SqlStaticHelper : public QObject {
    Q_OBJECT

public:
    explicit SqlStaticHelper(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QStringList driverList() const { return QSqlDatabase::drivers(); }
    Q_INVOKABLE bool isDriverAvailable(const QString& name) const {
        return QSqlDatabase::isDriverAvailable(name);
    }
};

// JS door for `require('qore:sql')`. Builds a namespace with QSqlDatabase /
// QSqlQuery constructors plus the static-like shims (addDatabase / drivers /
// isDriverAvailable) attached to the QSqlDatabase constructor object.
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* /*tracker*/)
{
    QJSValue ns = engine->newObject();

    ns.setProperty(QStringLiteral("QSqlDatabase"),
                   engine->newQMetaObject(&JsSqlDatabase::staticMetaObject));
    ns.setProperty(QStringLiteral("QSqlQuery"),
                   engine->newQMetaObject(&JsSqlQuery::staticMetaObject));

    auto* sqlHelper = new SqlStaticHelper(engine);
    QQmlEngine::setObjectOwnership(sqlHelper, QQmlEngine::CppOwnership);

    // Attach static-like helpers to the namespace's QSqlDatabase constructor
    // value (mutating the same underlying object the namespace holds).
    QJSValue installer = engine->evaluate(QStringLiteral(R"JS(
        (function(QSqlDatabase, helper) {
            QSqlDatabase.addDatabase = function(driver, name) {
                return name === undefined ? new QSqlDatabase(driver)
                                          : new QSqlDatabase(driver, name);
            };
            QSqlDatabase.drivers = function() {
                var qs = helper.driverList();
                var out = [];
                for (var i = 0; i < qs.length; i++) out.push(qs[i]);
                return out;
            };
            QSqlDatabase.isDriverAvailable = function(name) {
                return helper.isDriverAvailable(name);
            };
        })
    )JS"));
    installer.call({ ns.property(QStringLiteral("QSqlDatabase")),
                     engine->newQObject(sqlHelper) });

    return ns;
}

#include "sql-entrypoint.moc"

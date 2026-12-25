#pragma once

#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>

class QDBusInterface;
class QQmlEngine;
class EventTracker;

// JS-facing D-Bus interface wrapper. Uses composition (not inheritance) to
// avoid V4 routing through QDBusInterface's dynamic meta-object, which
// causes crashes when the engine tries to dispatch our Q_INVOKABLE methods
// via the D-Bus introspection-generated method table.
//
// Constructor bus argument: "session" (default) or "system".
//
// call(method, args)
//   Synchronous D-Bus method call. Returns a JS array of reply arguments,
//   or undefined on error (inspect lastError() for the message).
//
// callAsync(method, args, callback)
//   Async call. Invokes callback(argsArray, errorString) on completion.
//   Empty errorString means success.
//
// subscribe(signal, callback)
//   Connect to a D-Bus signal by name. Callback receives a JS array of
//   signal arguments. Returns true on success.
class JsDBusInterface : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DBusInterface)
    // The constructor needs service/path/interface strings QML cannot
    // supply at instantiation; without this the engine warns on module load.
    QML_UNCREATABLE("DBusInterface needs constructor arguments; "
                    "call it from JS via require('qore:dbus')")

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsDBusInterface(const QString& service,
                                const QString& path,
                                const QString& interface,
                                const QString& bus = QStringLiteral("session"));
    ~JsDBusInterface() override;

    // `signature` (optional): the D-Bus signature of `args` ("iiussssqaay").
    // Without it each JS value is sent as its natural type (number -> int or
    // double, array -> av), which a method declared with uint16/arrays/dicts
    // refuses. A bad value for the signature throws a TypeError.
    Q_INVOKABLE QJSValue call(const QString& method,
                              const QJSValue& args = QJSValue(),
                              const QString& signature = QString());

    Q_INVOKABLE void callAsync(const QString& method,
                               const QJSValue& args,
                               const QJSValue& callback,
                               const QString& signature = QString());

    Q_INVOKABLE bool subscribe(const QString& signal, const QJSValue& callback);

    Q_INVOKABLE bool    isValid()     const;
    Q_INVOKABLE QString lastError()   const;
    Q_INVOKABLE QString serviceName() const;
    Q_INVOKABLE QString objectPath()  const;
    Q_INVOKABLE QString ifaceName()   const;

private:
    QJSValue replyToJS(const QList<QVariant>& args) const;
    // What to send for `args`, typed by `signature` unless that is null; false
    // after throwing a TypeError.
    bool toArguments(const QJSValue& args, const QString& signature,
                     const QString& method, QVariantList* out) const;

    // Null for a service, path or interface that is no valid name, with the reason
    // in m_invalid: QDBusInterface would hand it to libdbus, which aborts.
    QDBusInterface* m_iface = nullptr;
    QString         m_invalid;

    static thread_local EventTracker* s_tracker;
};

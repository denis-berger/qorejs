#pragma once

#include "gc-pin.h"

#include <QDBusError>
#include <QJSValue>
#include <QtQmlIntegration>
#include <QObject>

#include <optional>

class QDBusInterface;
class QDBusMessage;
class QQmlEngine;
class EventTracker;

// JS-facing D-Bus interface wrapper. Uses composition (not inheritance) to
// avoid V4 routing through QDBusInterface's dynamic meta-object, which
// causes crashes when the engine tries to dispatch our Q_INVOKABLE methods
// via the D-Bus introspection-generated method table.
//
// Constructor bus argument: "session" (default) or "system". With any other, or
// with a name D-Bus does not allow, the object is not isValid() and lastError()
// says why.
//
// call(method, args)
//   Synchronous D-Bus method call. Returns a JS array of reply arguments,
//   or undefined on error: lastError() has the message, lastErrorName() the name.
//
// callAsync(method, args, callback)
//   Async call. Invokes callback(argsArray, errorString, errorName) on
//   completion. Both are empty on success, and neither is on an error.
//
// subscribe(signal, callback) / unsubscribe(signal)
//   Connect to a D-Bus signal by name. callback(argsArray, path, message), with who
//   sent it in message.service(). Returns true on success. unsubscribe() ends every
//   subscription of this object to that signal.
//
// setTimeout(ms)
//   For the later calls of this object, both kinds. Without an answer by then they fail
//   with org.freedesktop.DBus.Error.NoReply. -1, the default, is D-Bus's own 25 s.
//
// With a call in flight or a subscription the object is not garbage-collected.
// A subscription does not keep the process, though.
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
    Q_INVOKABLE bool unsubscribe(const QString& signal);

    // -1 or 1 to 2147483647; a RangeError for anything else.
    Q_INVOKABLE void setTimeout(double ms);
    Q_INVOKABLE int  timeout() const;
    // Whether the service may ask the user to authorize a call (polkit).
    Q_INVOKABLE void setInteractiveAuthorizationAllowed(bool enable);
    Q_INVOKABLE bool isInteractiveAuthorizationAllowed() const;

    Q_INVOKABLE bool    isValid()     const;
    Q_INVOKABLE QString lastError()   const;
    Q_INVOKABLE QString lastErrorName() const;
    Q_INVOKABLE QString serviceName() const;
    Q_INVOKABLE QString objectPath()  const;
    Q_INVOKABLE QString ifaceName()   const;

private:
    // A call or a subscription begins or ends: this object is pinned meanwhile.
    void hold();
    void letGo();

    // What to send for `args`, typed by `signature` unless that is null; false
    // after throwing a TypeError.
    bool toArguments(const QJSValue& args, const QString& signature,
                     const QString& method, QVariantList* out) const;

    QDBusMessage send(const QString& method, const QVariantList& args);
    QDBusError   error() const;

    // Null for a service, path or interface that is no valid name, with the reason
    // in m_invalid: QDBusInterface would hand it to libdbus, which aborts.
    QDBusInterface* m_iface = nullptr;
    QString         m_invalid;
    std::optional<QDBusError> m_error;      // of a call that went past m_iface
    int             m_holds = 0;
    GcPin           m_pin;

    static thread_local EventTracker* s_tracker;
};

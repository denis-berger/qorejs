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

// QDBusInterface for scripts. It holds one instead of being one: V4 crashes on the metaobject that
// Qt makes from the introspection. The API is in docs/qorejs/06-qore-namespace.md, "Qore.DBus".
//
// `bus` is "session" (default) or "system". With any other, or with a name D-Bus does not allow, it
// is not isValid(), and lastError() says why.
//
// With a call in flight or a subscription the object is not garbage-collected. A subscription does
// not keep the process, though.
class JsDBusInterface : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DBusInterface)
    // It needs its constructor's arguments. Without this the engine warns when the module loads.
    QML_UNCREATABLE("DBusInterface needs constructor arguments; "
                    "call it from JS via require('qore:dbus')")

public:
    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE JsDBusInterface(const QString& service,
                                const QString& path,
                                const QString& interface,
                                const QString& bus = QStringLiteral("session"));
    ~JsDBusInterface() override;

    // The reply as an array, undefined on an error (lastError(), lastErrorName()). `signature` is
    // the one of `args`; without it each value is sent as its natural type.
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

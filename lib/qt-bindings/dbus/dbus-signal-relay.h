#pragma once

#include "dbus-marshal.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>

// Forwards one D-Bus signal match (received as QDBusMessage) to a JS
// callback as (argsArray, objectPath) — the path is what tells a wildcard
// subscription (DBusConnection.subscribe with an empty path) which object
// sent it. Shared by QDBusInterface.subscribe and DBusConnection.subscribe;
// the latter returns the relay itself as the handle (unsubscribe()).
class DbusSignalRelay : public QObject {
    Q_OBJECT

public:
    DbusSignalRelay(QJSValue cb, QQmlEngine* engine, QObject* parent)
        : QObject(parent)
        , m_cb(std::move(cb))
        , m_engine(engine)
        , m_conn(QDBusConnection::sessionBus())
    {}

    // Connect this relay to (service, path, interface, member) on `conn`;
    // empty service/path match any. Remembers the match for unsubscribe().
    bool subscribe(const QDBusConnection& conn, const QString& service,
                   const QString& path, const QString& interface,
                   const QString& member)
    {
        m_conn = conn;
        m_service = service; m_path = path; m_interface = interface; m_member = member;
        m_connected = m_conn.connect(service, path, interface, member,
                                     this, SLOT(relay(QDBusMessage)));
        return m_connected;
    }

    // Idempotent; the relay stays a valid (inert) handle afterwards.
    Q_INVOKABLE void unsubscribe()
    {
        if (!m_connected)
            return;
        m_connected = false;
        m_conn.disconnect(m_service, m_path, m_interface, m_member,
                          this, SLOT(relay(QDBusMessage)));
    }

public slots:
    void relay(const QDBusMessage& msg)
    {
        if (!m_engine || !m_cb.isCallable())
            return;

        const auto& a = msg.arguments();
        QJSValue arr = m_engine->newArray(quint32(a.size()));

        for (qsizetype i = 0; i < a.size(); ++i)
            arr.setProperty(quint32(i), DbusMarshal::convertVariant(m_engine, a[i]));

        m_cb.call({ arr, QJSValue(msg.path()) });
    }

private:
    QJSValue        m_cb;
    QQmlEngine*     m_engine;
    QDBusConnection m_conn;
    QString         m_service, m_path, m_interface, m_member;
    bool            m_connected = false;
};

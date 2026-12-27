#pragma once

#include "dbus-marshal.h"
#include "gc-pin.h"
#include "js-call.h"
#include "js-dbus-message.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJSValue>
#include <QObject>
#include <QQmlEngine>

#include <functional>
#include <utility>

// Forwards one D-Bus signal match (received as QDBusMessage) to a JS
// callback as (argsArray, objectPath, message) — the path is what tells a wildcard
// subscription (DBusConnection.subscribe with an empty path) which object
// sent it, the message who (js-dbus-message.h). Shared by QDBusInterface.subscribe and DBusConnection.subscribe;
// the latter returns the relay itself as the handle (unsubscribe()).
class DbusSignalRelay : public QObject {
    Q_OBJECT

public:
    DbusSignalRelay(QJSValue cb, QQmlEngine& engine, const QDBusConnection& conn,
                    QObject* parent)
        : QObject(parent)
        , m_cb(std::move(cb))
        , m_engine(engine)
        , m_call(engine)
        , m_conn(conn)
    {}

    ~DbusSignalRelay() override { stop(); }

    // Connect this relay to (service, path, interface, member); empty
    // service/path match any. `ended` runs once, when the subscription is over.
    bool subscribe(const QString& service, const QString& path, const QString& interface,
                   const QString& member, std::function<void()> ended)
    {
        m_service = service; m_path = path; m_interface = interface; m_member = member;
        if (!m_conn.connect(service, path, interface, member,
                            this, SLOT(relay(QDBusMessage))))
            return false;
        m_ended = std::move(ended);
        return true;
    }

    // False when it was over already.
    bool stop()
    {
        const auto ended = std::exchange(m_ended, nullptr);
        if (!ended)
            return false;
        m_conn.disconnect(m_service, m_path, m_interface, m_member,
                          this, SLOT(relay(QDBusMessage)));
        ended();
        return true;
    }

    // Idempotent; the handle stays valid, and goes when the script drops it.
    Q_INVOKABLE void unsubscribe()
    {
        if (stop())
            handToScript(this);
    }

    QString member() const { return m_member; }

public slots:
    void relay(const QDBusMessage& msg)
    {
        if (!m_ended)
            return;     // on its way when the subscription ended
        const auto args = msg.arguments();
        QJSValue arr = m_engine.newArray(quint32(args.size()));
        for (qsizetype i = 0; i < args.size(); ++i)
            arr.setProperty(quint32(i), DbusMarshal::convertVariant(&m_engine, args[i]));

        const JsOutcome r = m_call(m_cb, { arr, QJSValue(msg.path()),
                                           m_engine.newQObject(JsDBusMessage::forScript(&msg)) });
        if (r.threw)
            qWarning("Uncaught exception in the handler of D-Bus signal %s: %s",
                     qPrintable(m_member), qPrintable(r.describe()));
    }

private:
    QJSValue              m_cb;
    QQmlEngine&           m_engine;
    JsCaller              m_call;
    QDBusConnection       m_conn;
    QString               m_service, m_path, m_interface, m_member;
    std::function<void()> m_ended;       // set while subscribed
};

#pragma once

#include <QDBusMessage>
#include <QObject>
#include <QQmlEngine>

// A call or a signal that arrived, for the function it was given to: message() of an
// exported object and the last argument of a signal callback. service() is the unique name
// of the sender, which the bus gives out. A copy, so a script may keep it.
class JsDBusMessage : public QObject {
    Q_OBJECT

public:
    explicit JsDBusMessage(const QDBusMessage& message) : m_message(message) {}

    // For the script to own; null for a null `message`.
    static JsDBusMessage* forScript(const QDBusMessage* message)
    {
        if (!message)
            return nullptr;
        auto* m = new JsDBusMessage(*message);
        QJSEngine::setObjectOwnership(m, QJSEngine::JavaScriptOwnership);
        return m;
    }

    Q_INVOKABLE QString service() const { return m_message.service(); }
    Q_INVOKABLE QString path() const { return m_message.path(); }
    Q_INVOKABLE QString interface() const { return m_message.interface(); }
    Q_INVOKABLE QString member() const { return m_message.member(); }
    Q_INVOKABLE QString signature() const { return m_message.signature(); }

private:
    const QDBusMessage m_message;
};

#pragma once

#include <QByteArray>
#include <QJSValue>   // complete type required: moc generates a metacall for write()
#include <QMetaMethod>
#include <QObject>
#include <QtQmlIntegration>

class JsRttSession;

// One RTT channel, from JsRttSession::channel(up, down). An object of its own, so that a pane of a
// UI binds to its channel and does not have to sort out the others:
//
//     Connections { target: session.channel(1); function onDataReceived(d) { … } }
//
// `down` < 0 means read-only. It survives close() and an error and goes on with the next open(). It
// belongs to the session.
class JsRttChannel : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(int up READ up CONSTANT)
    Q_PROPERTY(int down READ down NOTIFY downChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)

public:
    JsRttChannel(int up, int down, JsRttSession* session);

    int up() const { return m_up; }
    int down() const { return m_down; }
    void setDown(int down);

    // A label for a status bar ("log", "shell").
    QString name() const { return m_name; }
    void setName(const QString& n);

    // A string (as UTF-8), an ArrayBuffer or a typed array. Returns the number of bytes, all of
    // them: what the target has no room for yet follows by itself. -1 with a warning otherwise.
    Q_INVOKABLE qint64 write(const QJSValue& data);

    // Adds the session's line ending unless the text has it.
    Q_INVOKABLE qint64 writeLine(const QString& text);

    // From the session: bytes that were read.
    void feed(const QByteArray& raw);
    // Drops an incomplete character, which would else begin the text of the next connection.
    void clearPending() { m_pending.clear(); }

    // The length of `buf` without an incomplete UTF-8 sequence at its end.
    static int completeUtf8Prefix(const QByteArray& buf);

signals:
    // As read.
    void dataReceived(const QByteArray& data);
    // Complete UTF-8 only: the start of a character waits for its rest, which often comes with the
    // next read.
    void textReceived(const QString& text);

    void downChanged();
    void nameChanged();

private:
    qint64 writeBytes(const QByteArray& bytes);

    JsRttSession* m_session = nullptr;
    int m_up = -1;
    int m_down = -1;
    QString m_name;
    QByteArray m_pending;   // trailing incomplete UTF-8 sequence

    // To skip the decoding when nobody listens.
    QMetaMethod m_dataSig;
    QMetaMethod m_textSig;
};

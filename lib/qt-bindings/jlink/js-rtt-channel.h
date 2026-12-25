#pragma once

#include <QByteArray>
#include <QJSValue>   // complete type required: moc generates a metacall for write()
#include <QMetaMethod>
#include <QObject>
#include <QtQmlIntegration>

class JsRttSession;

// JsRttChannel — one RTT channel, vended by JsRttSession::channel(up, down)
// (plans/done/022-rtt-terminal.md §D2).
//
// Per-channel OBJECTS rather than a channel argument on the session: a
// channel-argument signal makes every handler start with `if (ch !== 1) return;`
// and forces each UI pane to repeat channel numbers. With an object per channel
// a pane binds directly:
//
//     Connections { target: session.channel(1); function onDataReceived(d) { … } }
//
// `down < 0` means read-only — the log channel. Channels survive a fatal error
// and re-bind on reopen, so a UI keeps its scrollback across an unplug.
//
// QML_ANONYMOUS: never constructed declaratively or from JS, only reached
// through session.channel(). Ownership is CppOwnership, set in the constructor.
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

    // A free-form label for a status bar ("log", "shell"). Purely cosmetic.
    QString name() const { return m_name; }
    void setName(const QString& n);

    // Bytes to the device. ONE arity-1 method doing its own type dispatch,
    // never a QString/QByteArray overload pair — V4 has no integer type and
    // same-arity overload resolution is a known hazard (quirk #11). Accepts a
    // string (sent as UTF-8), an ArrayBuffer or a typed array; anything else
    // warns and returns -1. Else the number of bytes, all of them: what the
    // target has no room for yet follows by itself.
    Q_INVOKABLE qint64 write(const QJSValue& data);

    // A distinct NAME rather than an overload of write(), for the same reason.
    // Appends the session's line ending when the text does not already end with
    // it.
    Q_INVOKABLE qint64 writeLine(const QString& text);

    // Called by the session with bytes from the backend. Not Q_INVOKABLE —
    // this is the internal feed, not part of the JS surface.
    void feed(const QByteArray& raw);
    // Drop any partial UTF-8 sequence. Called on close, so a reopen does not
    // prepend a fragment from the previous connection.
    void clearPending() { m_pending.clear(); }

    // Length of the longest prefix of `buf` that ends on a UTF-8 boundary.
    // Exposed for testing; a multi-byte sequence routinely straddles two reads.
    static int completeUtf8Prefix(const QByteArray& buf);

signals:
    // Raw bytes exactly as read, unbuffered. QByteArray auto-converts to an
    // ArrayBuffer on the JS side.
    void dataReceived(const QByteArray& data);
    // Complete UTF-8 only: a trailing partial sequence is withheld until its
    // remaining bytes arrive. Without this a non-ASCII log line shows
    // replacement characters at every chunk boundary.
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

    // Cached so feed() can skip the decode work entirely when nobody is
    // listening — on a hot channel this is two signal emissions per read.
    QMetaMethod m_dataSig;
    QMetaMethod m_textSig;
};

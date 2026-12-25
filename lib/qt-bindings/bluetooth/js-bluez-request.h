#pragma once

#include <QByteArray>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>
#include <QVariant>
#include <QVariantList>

#include <functional>

// One BlueZ call into an exported object that a script may answer: a GATT
// read / write, a pairing agent request. Emitted as the argument of a
// *Requested signal; the handler answers now — resolve(value) /
// reject(name) — or calls defer() and answers later (from a timer, a
// Promise's then, another request). A handler that does neither leaves the
// element's default answer (serve the stored value, store the write,
// reject an agent request). A script error while the handler runs refuses the
// request instead: what the handler meant to say is not known.
//
// After a deferred request is GC-collected unanswered, BlueZ gets
// org.bluez.Error.Failed. The first answer wins; later ones are ignored.
// Not deferred: the object is deleted right after the signal (a handler
// that kept it sees a dead object).
class JsBluezRequest : public QObject {
    Q_OBJECT
    // Q_PROPERTY, not plain getters (quirk #16: an emitted QObject*).
    Q_PROPERTY(QString device READ device CONSTANT)     // BlueZ object path
    Q_PROPERTY(QString address READ address CONSTANT)   // from the path
    Q_PROPERTY(int offset READ offset CONSTANT)         // GATT: long read / write
    Q_PROPERTY(int mtu READ mtu CONSTANT)
    Q_PROPERTY(QString link READ link CONSTANT)         // GATT: "LE" / "BR/EDR"
    Q_PROPERTY(QString type READ type CONSTANT)         // GATT write: "command" / "request" / "reliable"
    Q_PROPERTY(QByteArray value READ value CONSTANT)    // GATT write: the bytes (ArrayBuffer)
    // GATT write: BlueZ only asks whether this central may write; nothing is stored.
    Q_PROPERTY(bool prepareAuthorize READ prepareAuthorize CONSTANT)
    Q_PROPERTY(int passkey READ passkey CONSTANT)       // agent: RequestConfirmation
    Q_PROPERTY(QString uuid READ uuid CONSTANT)         // agent: AuthorizeService
    Q_PROPERTY(bool answered READ answered NOTIFY answeredChanged)
    Q_PROPERTY(bool deferred READ deferred CONSTANT)

public:
    // value -> reply args, or an error (errName "org.bluez.Error.X" + text). An invalid
    // value: resolve() without an argument.
    using Finish = std::function<bool(const QVariant& value, QVariantList* args,
                                      QString* errName, QString* errText)>;

    JsBluezRequest(const QDBusMessage& call, const QDBusConnection& conn, Finish finish,
                   QObject* parent = nullptr);
    ~JsBluezRequest() override;

    // Emit a signal of `element` (via `emitFn`), then apply `fallback` unless answered /
    // deferred.
    static void dispatch(JsBluezRequest* request, const QObject* element,
                         const std::function<void()>& emitFn,
                         const std::function<void(JsBluezRequest*)>& fallback);

    Q_INVOKABLE void defer();
    // V4 drops a trailing undefined: resolve(undefined) arrives as resolve() (quirk #43).
    Q_INVOKABLE void resolve(const QVariant& value = QVariant());
    // name: "NotPermitted" -> org.bluez.Error.NotPermitted (a dotted name as is). One
    // D-Bus would not send goes out as org.bluez.Error.Failed.
    Q_INVOKABLE void reject(const QString& name = QStringLiteral("Failed"),
                            const QString& message = QString());

    QString device() const { return m_device; }
    QString address() const;
    int offset() const { return m_offset; }
    int mtu() const { return m_mtu; }
    QString link() const { return m_link; }
    QString type() const { return m_type; }
    QByteArray value() const { return m_value; }
    bool prepareAuthorize() const { return m_prepareAuthorize; }
    int passkey() const { return m_passkey; }
    QString uuid() const { return m_uuid; }
    bool answered() const { return m_answered; }
    bool deferred() const { return m_deferred; }

    // Set by the creator.
    void setOptions(const QVariantMap& options);   // GATT a{sv}
    void setDevice(const QString& path) { m_device = path; }
    void setValue(const QByteArray& v) { m_value = v; }
    void setPasskey(int p) { m_passkey = p; }
    void setUuid(const QString& u) { m_uuid = u; }

signals:
    void answeredChanged();

private:
    void send(const QDBusMessage& reply);

    QDBusMessage m_call;
    QDBusConnection m_conn;
    Finish m_finish;
    bool m_answered = false;
    bool m_deferred = false;
    QString m_device;
    int m_offset = 0;
    int m_mtu = 0;
    QString m_link;
    QString m_type;
    QByteArray m_value;
    bool m_prepareAuthorize = false;
    int m_passkey = -1;
    QString m_uuid;
};

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>

class QSocketNotifier;

// The LE PHY of a link, over a raw HCI socket: neither BlueZ nor Qt tells it. The kernel's structs
// are in the .cpp, so that this needs no libbluetooth.
//
// Finding the link needs no privilege, sending a command needs CAP_NET_RAW: without it request() ends
// in errorOccurred(). After an adapter was unplugged the next call looks for it again.
class JsLePhy : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LePhy)
    Q_PROPERTY(QString adapter READ adapter WRITE setAdapter NOTIFY adapterChanged)

public:
    Q_INVOKABLE explicit JsLePhy(QObject* parent = nullptr);
    ~JsLePhy() override;

    QString adapter() const { return m_adapter; }
    void setAdapter(const QString& a);

    // { tx, rx } or { error }. Waits for the controller, up to a second.
    Q_INVOKABLE QVariantMap read(const QString& address);
    // `phys` is "1m", "2m", "coded" or a set "2m,1m"; `coding` "s2", "s8" or "" for any. False when
    // the command could not be sent, else the outcome comes as `updated` or `errorOccurred`.
    Q_INVOKABLE bool request(const QString& address, const QString& phys,
                             const QString& coding = QString());

signals:
    void adapterChanged();
    // For every change on the adapter, also one that the peer began. `status` is 0 or an HCI error,
    // tx and rx are "1M", "2M" or "Coded".
    void updated(const QString& address, const QString& tx, const QString& rx, int status);
    void errorOccurred(const QString& message);

private:
    bool ensureSocket(QString* err);
    void closeSocket();
    int handleOf(const QString& address, QString* err) const;
    QString addressOf(int handle) const;
    bool sendCommand(quint16 opcode, const QByteArray& params, QString* err);
    void onReadable();
    void handleEvent(const QByteArray& ev);
    void deliverHeld();

    QString m_adapter = QStringLiteral("hci0");
    int m_dev = -1;
    int m_fd = -1;
    QSocketNotifier* m_notifier = nullptr;
    QList<QByteArray> m_held;           // events that came while read() waited
    // Set PHY commands without their Command Status, oldest first: it names no link.
    QStringList m_sent;
};

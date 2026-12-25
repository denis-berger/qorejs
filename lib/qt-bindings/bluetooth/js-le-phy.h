#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QtQmlIntegration>

class QSocketNotifier;

// LE PHY of a live connection, over a raw HCI socket (plans/027-wui-local-home.md
// §8.3). Neither BlueZ's D-Bus API nor Qt Bluetooth exposes the PHY, so this
// speaks HCI directly: LE Read PHY (0x2030) and LE Set PHY (0x2032), and
// listens for LE PHY Update Complete. No libbluetooth: the few structs are
// spelled out in the .cpp.
//
//   var phy = new bt.LePhy();          // adapter "hci0"
//   phy.read("AA:BB:CC:DD:EE:FF")      // -> {tx: "1M", rx: "1M"} or {error}
//   phy.updated.connect(function (address, tx, rx, status) { ... });
//   phy.request(address, "2m")         // "1m" | "2m" | "coded" | a set "2m,1m";
//                                      // coding "s2" | "s8" | "" (any)
//
// Finding the link's handle (HCIGETCONNINFO) needs no privilege; SENDING a
// command on a raw HCI socket needs CAP_NET_RAW (root on most targets) —
// request() then fails with errorOccurred("…: Operation not permitted").
// `updated` fires for every PHY change the adapter reports, including ones
// the peer started. An adapter that is unplugged ends in errorOccurred; the next
// call looks for it again.
class JsLePhy : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LePhy)
    Q_PROPERTY(QString adapter READ adapter WRITE setAdapter NOTIFY adapterChanged)

public:
    Q_INVOKABLE explicit JsLePhy(QObject* parent = nullptr);
    ~JsLePhy() override;

    QString adapter() const { return m_adapter; }
    void setAdapter(const QString& a);

    // Synchronous (waits ≤ 1 s for the controller): {tx, rx} names, or
    // {error: "..."}.
    Q_INVOKABLE QVariantMap read(const QString& address);
    // Asks the controller to move the link; the outcome arrives as `updated`
    // (or errorOccurred). Returns false when the command could not be sent.
    Q_INVOKABLE bool request(const QString& address, const QString& phys,
                             const QString& coding = QString());

signals:
    void adapterChanged();
    // status 0 = success (HCI error code otherwise); tx/rx "1M" | "2M" | "Coded".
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

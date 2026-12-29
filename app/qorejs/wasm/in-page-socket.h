#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// A WebSocket look-alike whose far end is the page: the BLE link of the state seam
// (plans/027-wui-local-home.md §8.3). The page has navigator.bluetooth and cuts the frames into
// chunks (lib/ble-frames.js). The global `BleLink`, with as much of a WebSocket as
// remote-state-host.js and lib/device-remote.qml use.
//
//   engine -> page   open(url)  -> window.__qoreBleOpen(url)
//                    send(text) -> window.__qoreBleSend(text)
//                    close()    -> window.__qoreBleClose(code, reason)
//   page -> engine   window.__qoreBleIn.connected(info) / .message(text) /
//                    .closed(code, reason) / .error(text)   (embind)
//
// What the page calls is delivered from the event loop, as with a socket.
class InPageSocket : public QObject {
    Q_OBJECT
public:
    explicit InPageSocket(QObject* parent = nullptr);
    ~InPageSocket() override;

    Q_INVOKABLE void open(const QString& url, const QVariantMap& options = {});
    Q_INVOKABLE void send(const QString& text);
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());
    Q_INVOKABLE QString url() const { return m_url; }
    // {name, mtu}, as the page reported it; empty while the link is down. The app sees it as
    // `Remote.link`.
    Q_INVOKABLE QVariantMap linkInfo() const { return m_linkInfo; }
    void setLinkInfo(const QVariantMap& info) { m_linkInfo = info; }

    static InPageSocket* instance();

signals:
    void connected();
    void message(const QString& text);
    void closed(int code, const QString& reason);
    void error(const QString& reason);
    void sslErrors(const QStringList& errors);     // never emitted; the host connects it

private:
    QString m_url;
    QVariantMap m_linkInfo;
};

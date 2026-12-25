#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

// A WebSocket look-alike whose far end is page JS (plans/027-wui-local-home.md
// §8.3): the state seam's BLE link kind. The page owns navigator.bluetooth and
// the chunk framing (lib/ble-frames.js); whole text frames cross here by
// function call. Same signals and methods as JsWebSocketClient as far as
// remote-state-host.js and lib/device-remote.qml use them, so a `ble:` url
// needs no other change there. Exposed as the global `BleLink`
// (wasm-mode.cpp, remote-state host only).
//
//   engine -> page   open(url)  -> window.__qoreBleOpen(url)
//                    send(text) -> window.__qoreBleSend(text)
//                    close()    -> window.__qoreBleClose(code, reason)
//   page -> engine   window.__qoreBleIn.connected(info) / .message(text) /
//                    .closed(code, reason) / .error(text)   (embind)
//
// Page events are delivered on a later event-loop turn, like a socket's.
class InPageSocket : public QObject {
    Q_OBJECT
public:
    explicit InPageSocket(QObject* parent = nullptr);
    ~InPageSocket() override;

    Q_INVOKABLE void open(const QString& url, const QVariantMap& options = {});
    Q_INVOKABLE void send(const QString& text);
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());
    Q_INVOKABLE QString url() const { return m_url; }
    // What the page reported at link-up ({name, mtu} for BLE) — Device.Remote
    // shows it as `Remote.link`. Empty while down.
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

#pragma once

#include <QAbstractSocket>
#include <QList>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include "log-backend.h"   // LogBackend base (from the Log plugin, liblog-module.so)

class QTcpServer;
class QTcpSocket;

// NetworkBackend — a LogBackend that ships each accepted record OUT over a
// socket to a configured host:port (plan §7.1, `Qore.LogNet`). It is a SINK,
// never a source: no record flows in. `deferred() == true` because a socket is
// main-thread-only, so LogCore drains it via the main-thread flush, never inline
// on the emitting thread.
//
// This plugin lives OUTSIDE lib/log (which is pure Core+Qml, host-portable) so
// that linking Qt6::Network stays off the Log plugin. It subclasses LogBackend
// across the .so boundary (liblog-module.so exports the vtable/staticMetaObject),
// mirroring how the Qore.* plugins link libqore-core.so.
//
// Two doors, like every Qore.* plugin:
//   - QML:  import Qore.LogNet → NetworkBackend { host; port; ... } element
//   - JS:   const { NetworkBackend } = require('qore:lognet')
// Register it on the Log singleton after configuring: Log.addBackend(nb).
//
// Transport role (plan §7.1) is the `mode` property:
//   - "connect" (default): dial OUT to host:port (a collector). TCP or UDP.
//   - "listen": BIND port and accept incoming clients (a dev laptop `nc device
//     port` tails). Each record is BROADCAST to every connected client; records
//     emitted with no client connected are dropped (the ring holds history).
//     TCP only (udp+listen warns). A client MAY narrow what it receives by
//     sending a newline-framed JSON control line, e.g.
//       {"default":"off","filters":{"net":"inf","sys.*":"wrn"}}
//     driving that connection's own LogFilter (`default` -> setDefaultLevel,
//     each `filters` entry -> setFilter). No control line -> pass-through (a
//     dumb `nc` gets everything the static filter let through). Inbound bytes
//     are ONLY this filter spec — a client narrows its subscription, never
//     injects a record. Broadcast is two-stage: the static per-backend filter
//     (LogBackend, applied by LogCore) THEN the per-connection LogFilter.
//
// Formats `line` + `json`; the static per-backend filter is inherited from
// LogBackend.
class NetworkBackend : public LogBackend {
    Q_OBJECT
    QML_NAMED_ELEMENT(NetworkBackend)

    // Collector to dial. `host` may be an IP or a hostname (connectToHost
    // resolves it). Config is set right after construction (QML property block
    // or JS assignment), before the first record, so a lazy first-emit connect
    // sees the final values.
    Q_PROPERTY(QString host MEMBER m_host)
    Q_PROPERTY(int port MEMBER m_port)
    // Wire format: "line" (decorated text, default — nc/tail friendly),
    // "json" (JSONL, one object per line — for aggregators), or "syslog"
    // (RFC 5424 — for real syslog collectors).
    Q_PROPERTY(QString format MEMBER m_format)
    // RFC 5424 facility token (syslog format only): kern/user/.../local0..7.
    // Ignored by `line`/`json`. Default "local0" (=16).
    Q_PROPERTY(QString facility MEMBER m_facility)
    // Transport: "tcp" (default) or "udp". In "connect" mode both dial connected
    // (connectToHost), so a UDP hostname resolves the same way. "listen" mode is
    // TCP-only (udp+listen is ignored with a warning).
    Q_PROPERTY(QString transport MEMBER m_transport)
    // Transport role: "connect" (dial OUT, default) or "listen" (bind + accept).
    Q_PROPERTY(QString mode MEMBER m_mode)

public:
    Q_INVOKABLE explicit NetworkBackend(QObject* parent = nullptr);

    // A socket/server must be touched on the main thread only → deferred drain.
    bool deferred() const override { return true; }

    // Eagerly establish the transport (dial in connect mode, bind+accept in
    // listen mode) instead of waiting for the first record. Useful in listen
    // mode so a client can connect before anything is logged. Idempotent.
    Q_INVOKABLE void start();

    void emitRecord(const LogRecord& r) override;

private:
    // Per accepted client (listen mode): its socket, a read buffer for framing
    // newline-delimited control lines, and its own subscription LogFilter
    // (applied only once the client has sent at least one control line;
    // otherwise pass-through).
    struct ClientConn {
        QTcpSocket* sock = nullptr;
        QByteArray inbuf;
        LogFilter filter;
        bool hasFilter = false;
    };

    bool isListen() const;
    void ensureTransport();            // dial (connect) or bind (listen), once
    void ensureSocket();               // connect mode: create m_socket
    void ensureServer();               // listen mode: create + bind m_server
    void onClientData(ClientConn* cc); // buffer + parse control lines
    QByteArray serialize(const LogRecord& r) const;

    QString m_host;
    int m_port = 0;
    QString m_format = QStringLiteral("line");
    QString m_facility = QStringLiteral("local0");
    QString m_transport = QStringLiteral("tcp");
    QString m_mode = QStringLiteral("connect");

    QAbstractSocket* m_socket = nullptr;   // connect mode: lazily created, owned
    QTcpServer* m_server = nullptr;        // listen mode: lazily created, owned
    QList<ClientConn*> m_clients;          // listen mode: accepted connections (owned)
};

// console-server — embedding demo: host the qorejs runtime in a C++ Qt app and
// expose a line-oriented JS REPL over TCP. The C++ analog of
// examples/telnet-repl.js — same Repl core (so clients get the same evaluate +
// per-connection console.log capture), but the transport is plain C++
// QTcpServer/QTcpSocket and the host is a QCoreApplication.
//
// This is the "drop a debug/maintenance console into your Qt app" shape (B+C),
// in its ISOLATED form: each accepted connection gets its OWN QQmlEngine (and
// its own Repl) wired by installRuntimeOn() against the ONE process-wide
// EventTracker — the tracker is a per-THREAD resource, so every engine on this
// thread must share it (quirk #22). Connections therefore do not share globals.
// This is the C++ shape of the `Session` primitive telnet-repl.js uses; an
// embedder that wants it from JS reaches for Session instead.
//
//   ./build/qore-console-server [port]   # default 127.0.0.1:0 (ephemeral, printed)
//   telnet 127.0.0.1 <port>
//
// SECURITY: remote code execution by design — plaintext, no auth, loopback only.
// Only this example links Qt6::Network; the qorejs binary and qore-runtime lib
// stay Core+Qml. Run from the build dir so the Qore QML plugin resolves.

#include "runtime-setup.h"
#include "event-tracker.h"
#include "repl.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QJSValue>
#include <QQmlEngine>
#include <QTcpServer>
#include <QTcpSocket>
#include <QDebug>

#include <cstdio>

// One accepted connection. Reads line-by-line, evaluates via its own Repl
// core, and writes the captured log + result back over the socket. Parented to
// nothing; it adopts the socket and self-deletes (taking the socket with it)
// when the socket disconnects.
class ConsoleSession : public QObject {
    Q_OBJECT
public:
    ConsoleSession(QTcpSocket* socket, EventTracker& tracker)
        : m_sock(socket)
    {
        m_sock->setParent(this);   // session owns the socket

        // This connection's own engine, on the host's loop and the host's
        // tracker. installExitGlobal=false so a client cannot kill the server;
        // installPosixSignals=false so the host keeps its own handlers. Both
        // engine and Repl are children, so the disconnect->deleteLater below
        // tears the whole session down — and it runs from a Qt signal, not from
        // inside a JS frame, so no deferral is needed.
        m_engine = new QQmlEngine(this);
        RuntimeOptions opts;
        opts.installExitGlobal   = false;
        opts.installPosixSignals = false;
        installRuntimeOn(*m_engine, tracker, opts);
        m_repl = new Repl(*m_engine, m_engine);
        write("qorejs console REPL — JS, one line at a time; .exit to close\n> ");
        connect(m_sock, &QTcpSocket::readyRead, this, &ConsoleSession::onReadyRead);
        connect(m_sock, &QTcpSocket::disconnected, this, &QObject::deleteLater);
    }

private:
    void onReadyRead()
    {
        m_pending += QString::fromUtf8(m_sock->readAll());
        int nl;
        while ((nl = m_pending.indexOf('\n')) >= 0) {
            QString line = m_pending.left(nl);
            m_pending = m_pending.mid(nl + 1);
            if (line.endsWith('\r'))
                line.chop(1);                 // strip telnet CR
            if (line.trimmed() == ".exit") {
                write("bye\n");
                m_sock->disconnectFromHost();
                return;
            }
            // Same core as qorejs -i / telnet-repl.js: {result, log}, where
            // `log` is console.log/print captured during this eval (forwarded
            // here, not to host stdout) and `result` is the value. Repl returns
            // a QJSValue, which is safe here because it is read on the SAME
            // engine that made it — the reason JS-side Session forwards through
            // QVariant instead is that its caller is a DIFFERENT engine.
            const QJSValue r = m_repl->evaluateLogged(line);
            const QString log    = r.property("log").toString();
            const QString result = r.property("result").toString();
            if (!log.isEmpty())
                write(log);
            if (!result.isEmpty())
                write(result + '\n');
            write("> ");
        }
    }

    void write(const QString& s) { m_sock->write(s.toUtf8()); }

    QTcpSocket* m_sock;
    QQmlEngine* m_engine = nullptr;
    Repl*       m_repl   = nullptr;
    QString     m_pending;
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // Host owns the loop: a no-op quit fn means finishing scripts can't kill
    // the server; exit()/signal handling stay out of the embed (clients close
    // their own connection with `.exit`).
    EventTracker tracker;
    tracker.setQuitFn([] {});

    const quint16 port = app.arguments().size() > 1
        ? app.arguments().at(1).toUShort()   // 0 / invalid → ephemeral
        : 0;

    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost, port)) {
        qWarning().noquote() << "listen failed:" << server.errorString();
        return 1;
    }
    // Banner to stdout (flushed): there's no main.cpp message handler in this
    // embed, so qInfo would land on stderr by default — keep the "listening on"
    // line where users and wrappers expect it, and available immediately.
    std::fprintf(stdout, "console-server listening on 127.0.0.1:%d\n",
                 int(server.serverPort()));
    std::fflush(stdout);

    QObject::connect(&server, &QTcpServer::newConnection, &app, [&] {
        while (server.hasPendingConnections())
            new ConsoleSession(server.nextPendingConnection(), tracker);
    });

    return app.exec();
}

#include "console-server.moc"

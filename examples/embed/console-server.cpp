// A Qt program with a console for JavaScript over TCP: examples/telnet-repl.js in C++.
//
//   ./build/qore-console-server [port]   # default: a free one, printed
//   telnet 127.0.0.1 <port>
//
// Each connection has an engine of its own, so globals are not shared. All of them take the
// one EventTracker of the thread.
//
// SECURITY: whoever connects can run anything. No password, no encryption, loopback only.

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

// A connection. Takes the socket, and deletes itself when that disconnects.
class ConsoleSession : public QObject {
    Q_OBJECT
public:
    ConsoleSession(QTcpSocket* socket, EventTracker& tracker)
        : m_sock(socket)
    {
        m_sock->setParent(this);   // session owns the socket

        // No exit() global: a client must not end the server. No signal handlers: they are the
        // host's. Engine and Repl go with this object, by a signal and never from within JavaScript.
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
            // As in `qorejs -i`: { result, log }, where `log` is what console.log() and print()
            // wrote meanwhile.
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

    // Nothing to do on "quit": a script that ends must not end the server.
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
    // stdout, since qInfo() goes to stderr.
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

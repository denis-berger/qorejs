// qorelog-network — ship records over TCP with QoreLog::NetworkBackend from
// plain C++ (no QML). Configuration is the backend's Qt properties, the same
// names the `Log.Net` QML element and qorejs's require('qore:lognet') expose:
//   host, port, format ("line" | "json" | "syslog"), facility,
//   transport ("tcp" | "udp"), mode ("connect" | "listen").
//
// To keep the example self-contained it runs its own collector (a QTcpServer
// on an ephemeral port) and checks what arrives. Against a real collector, drop
// the server and point host/port at it, e.g. `nc -lk 5140` + port 5140.
//
// NetworkBackend is DEFERRED (deferred() == true): a socket is main-thread
// only, so LogCore drains it from the event loop, never inline in qCInfo. The
// app must therefore be running exec() for records to leave the process.
//
//   qorelog-network   → exit 0 iff the collector got the expected JSON lines
#include <qorelog/log-core.h>
#include <qorelog/network-backend.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <cstdio>

Q_LOGGING_CATEGORY(lcNet, "net")
Q_LOGGING_CATEGORY(lcApp, "app")

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // --- the collector (stand-in for syslog-ng / vector / `nc -lk`) ---
    QTcpServer collector;
    if (!collector.listen(QHostAddress::LocalHost, 0))
        return 2;
    QStringList received;   // "level category msg" per JSON line
    QObject::connect(&collector, &QTcpServer::newConnection, [&] {
        QTcpSocket* s = collector.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, [&, s] {
            while (s->canReadLine()) {
                const QJsonObject o = QJsonDocument::fromJson(s->readLine()).object();
                received << QStringLiteral("%1 %2 %3").arg(o["level"].toString(),
                                                          o["cat"].toString(),
                                                          o["msg"].toString());
                std::printf("collector got: %s\n", qPrintable(received.last()));
                if (received.size() == 2)
                    app.quit();
            }
        });
    });

    // --- the device side: QoreLog + a network sink ---
    QoreLog::LogCore::installOnce();
    auto* nb = new QoreLog::NetworkBackend;
    nb->setProperty("host", QStringLiteral("127.0.0.1"));
    nb->setProperty("port", int(collector.serverPort()));
    nb->setProperty("format", QStringLiteral("json"));   // JSONL, one object per line
    nb->setDefaultLevel(QtInfoMsg);                      // the wire skips debug chatter
    QoreLog::LogCore::instance()->addBackend(nb);        // core owns it from here

    qCDebug(lcNet) << "probing";         // filtered out by the backend
    qCInfo(lcApp) << "started";          // shipped
    qCWarning(lcNet) << "link flapping";  // shipped

    QTimer::singleShot(3000, &app, [&] { app.exit(1); });   // collector never heard
    if (app.exec() != 0)
        return 1;

    const QStringList want = {
        QStringLiteral("INF app started"),
        QStringLiteral("WRN net link flapping"),
    };
    return received == want ? 0 : 1;
}

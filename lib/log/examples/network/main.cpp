// NetworkBackend from C++, sending JSON lines to an in-process collector
// (for a real one, e.g. `nc -lk 5140`, drop the QTcpServer). The backend is
// deferred: records only leave while the event loop runs.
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

    QTcpServer collector;
    if (!collector.listen(QHostAddress::LocalHost, 0))
        return 2;
    QStringList received;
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

    QoreLog::LogCore::installOnce();
    auto* nb = new QoreLog::NetworkBackend;
    nb->setProperty("host", QStringLiteral("127.0.0.1"));
    nb->setProperty("port", int(collector.serverPort()));
    nb->setProperty("format", QStringLiteral("json"));
    nb->setDefaultLevel(QtInfoMsg);
    QoreLog::LogCore::instance()->addBackend(nb);

    qCDebug(lcNet) << "probing";          // filtered out
    qCInfo(lcApp) << "started";
    qCWarning(lcNet) << "link flapping";

    QTimer::singleShot(3000, &app, [&] { app.exit(1); });
    if (app.exec() != 0)
        return 1;

    const QStringList want = {
        QStringLiteral("INF app started"),
        QStringLiteral("WRN net link flapping"),
    };
    return received == want ? 0 : 1;
}

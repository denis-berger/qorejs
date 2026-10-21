// NetworkBackend (QoreLog::Net) as plain C++: line / json / syslog wire
// formats over TCP connect mode, syslog over UDP, and listen mode with a
// client's per-connection filter control line. emitRecord is driven
// directly — no LogCore fan-out needed to test the sink.
#include <qorelog/network-backend.h>

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QtTest>

using QoreLog::LogRecord;
using QoreLog::NetworkBackend;

namespace {

LogRecord rec(const char* cat, QtMsgType type, const char* msg)
{
    LogRecord r;
    r.category = QString::fromLatin1(cat);
    r.type = type;
    r.msg = QString::fromLatin1(msg);
    r.timestampMs = 1700000000123;
    return r;
}

// Accept one connection on `server` and read until `lines` newlines arrived.
QStringList readLines(QTcpServer& server, int lines)
{
    if (!server.waitForNewConnection(5000))
        return {};
    QTcpSocket* s = server.nextPendingConnection();
    QByteArray buf;
    QElapsedTimer t;
    t.start();
    while (buf.count('\n') < lines && t.elapsed() < 5000) {
        QCoreApplication::processEvents();
        if (s->bytesAvailable() || s->waitForReadyRead(50))
            buf += s->readAll();
    }
    return QString::fromUtf8(buf).split(u'\n', Qt::SkipEmptyParts);
}

quint16 freePort()
{
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    return probe.serverPort();
}

} // namespace

class TestNetworkBackend : public QObject {
    Q_OBJECT

private slots:
    void lineFormat()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        NetworkBackend nb;
        nb.setProperty("host", QStringLiteral("127.0.0.1"));
        nb.setProperty("port", int(server.serverPort()));
        QVERIFY(nb.deferred());

        LogRecord located = rec("net", QtWarningMsg, "link flap");
        located.file = QStringLiteral("file:///x/net.qml");
        located.line = 12;
        nb.emitRecord(located);   // written while still connecting — buffered
        const QStringList lines = readLines(server, 1);
        QCOMPARE(lines.size(), 1);
        QVERIFY2(QRegularExpression(QStringLiteral(
                     R"(^\[\d\d:\d\d:\d\d\.\d{3}\] \[WRN\] \[net\] link flap  @ net\.qml:12$)"))
                     .match(lines[0]).hasMatch(), qPrintable(lines[0]));
    }

    void jsonFormat()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        NetworkBackend nb;
        nb.setProperty("host", QStringLiteral("127.0.0.1"));
        nb.setProperty("port", int(server.serverPort()));
        nb.setProperty("format", QStringLiteral("json"));
        nb.emitRecord(rec("db", QtInfoMsg, "q1"));
        nb.emitRecord(rec("db", QtCriticalMsg, "q2"));
        const QStringList lines = readLines(server, 2);
        QCOMPARE(lines.size(), 2);
        const QJsonObject o = QJsonDocument::fromJson(lines[1].toUtf8()).object();
        QCOMPARE(o.value(QStringLiteral("level")).toString(), QStringLiteral("ERR"));
        QCOMPARE(o.value(QStringLiteral("cat")).toString(), QStringLiteral("db"));
        QCOMPARE(o.value(QStringLiteral("msg")).toString(), QStringLiteral("q2"));
        QCOMPARE(o.value(QStringLiteral("ts")).toInteger(), qint64(1700000000123));
        QVERIFY(!o.contains(QStringLiteral("loc")));
    }

    void syslogOverTcp()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost, 0));
        NetworkBackend nb;
        nb.setProperty("host", QStringLiteral("127.0.0.1"));
        nb.setProperty("port", int(server.serverPort()));
        nb.setProperty("format", QStringLiteral("syslog"));
        nb.setProperty("facility", QStringLiteral("local3"));
        nb.emitRecord(rec("sys", QtInfoMsg, "two\nlines"));
        const QStringList lines = readLines(server, 1);
        QCOMPARE(lines.size(), 1);
        // local3 = 19 → PRI 19*8 + Informational 6 = 158. LF folded to a space.
        QVERIFY2(QRegularExpression(QStringLiteral(
                     R"(^<158>1 2023-11-14T22:13:20\.123Z \S+ \S+ \d+ - \[meta category="sys"\] two lines$)"))
                     .match(lines[0]).hasMatch(), qPrintable(lines[0]));
    }

    void syslogOverUdp()
    {
        QUdpSocket rx;
        QVERIFY(rx.bind(QHostAddress::LocalHost, 0));
        NetworkBackend nb;
        nb.setProperty("host", QStringLiteral("127.0.0.1"));
        nb.setProperty("port", int(rx.localPort()));
        nb.setProperty("format", QStringLiteral("syslog"));
        nb.setProperty("transport", QStringLiteral("udp"));
        nb.emitRecord(rec("u", QtCriticalMsg, "dgram"));
        QTRY_VERIFY(rx.hasPendingDatagrams());
        QByteArray d(int(rx.pendingDatagramSize()), '\0');
        rx.readDatagram(d.data(), d.size());
        QVERIFY2(d.startsWith("<131>1 "), d.constData());   // local0 128 + Error 3
        QVERIFY(d.contains("dgram"));
    }

    void listenBroadcastWithClientFilter()
    {
        const quint16 port = freePort();
        NetworkBackend nb;
        nb.setProperty("mode", QStringLiteral("listen"));
        nb.setProperty("host", QStringLiteral("127.0.0.1"));
        nb.setProperty("port", int(port));
        nb.start();

        QTcpSocket plain, narrowed;
        plain.connectToHost(QHostAddress::LocalHost, port);
        narrowed.connectToHost(QHostAddress::LocalHost, port);
        QVERIFY(plain.waitForConnected(5000));
        QVERIFY(narrowed.waitForConnected(5000));
        narrowed.write(R"({"default":"off","filters":{"keep":"inf"}})" "\n");
        narrowed.flush();
        // Let the backend accept both clients and read the control line.
        QTest::qWait(200);

        nb.emitRecord(rec("drop", QtCriticalMsg, "for-plain-only"));
        nb.emitRecord(rec("keep", QtInfoMsg, "for-both"));

        QByteArray a, b;
        QTRY_VERIFY((a += plain.readAll()).count('\n') == 2);
        QTRY_VERIFY((b += narrowed.readAll()).count('\n') == 1);
        QVERIFY(a.contains("for-plain-only") && a.contains("for-both"));
        QVERIFY(b.contains("for-both") && !b.contains("for-plain-only"));
    }

    void noPortDropsSilently()
    {
        NetworkBackend nb;
        nb.setProperty("host", QStringLiteral("127.0.0.1"));
        nb.emitRecord(rec("x", QtInfoMsg, "nowhere"));   // must not crash or connect
        nb.start();
    }
};

QTEST_GUILESS_MAIN(TestNetworkBackend)
#include "tst_networkbackend.moc"

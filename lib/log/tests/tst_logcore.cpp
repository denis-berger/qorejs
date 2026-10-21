// LogCore — the process-global dispatch state, driven from plain C++ (no QML):
// handler chaining, category registry, rule merging, the history ring, inject,
// sync vs deferred backends, removeBackend, muteChain, origin attribution, the
// record<->map helpers, and FileBackend output.
//
// LogCore is a process singleton and the handler is installed once, so the
// test functions share it: each one uses its own category names and reads
// only what it logged.
#include <qorelog/file-backend.h>
#include <qorelog/log-backend.h>
#include <qorelog/log-core.h>

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>
#include <QMessageLogger>
#include <QPointer>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace QoreLog;

namespace {

// The "host" handler LogCore chains to (qorejs's scriptMessageHandler in real
// life). Records what reached it.
struct Chained {
    QtMsgType type;
    QString category;
    QString msg;
};
QList<Chained> g_chained;

void hostHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    g_chained.append({ type, QString::fromLatin1(ctx.category), msg });
}

class RecordingBackend : public LogBackend {
public:
    explicit RecordingBackend(bool deferred) : m_deferred(deferred) {}
    bool deferred() const override { return m_deferred; }
    void emitRecord(const LogRecord& r) override { records.append(r); }
    QStringList msgs() const
    {
        QStringList out;
        for (const LogRecord& r : records)
            out << r.msg;
        return out;
    }
    QList<LogRecord> records;

private:
    bool m_deferred;
};

QList<QVariantMap> historyFor(const QString& category)
{
    QList<QVariantMap> out;
    const QVariantList h = LogCore::instance()->history();
    for (const QVariant& v : h) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("category")).toString() == category)
            out << m;
    }
    return out;
}

LogRecord makeRecord(const QString& cat, QtMsgType type, const QString& msg,
                     const QString& origin = {})
{
    LogRecord r;
    r.category = cat;
    r.type = type;
    r.msg = msg;
    r.origin = origin;
    return r;
}

// A receiver whose session the test's origin resolver reports.
QString resolveBySessionProperty(const QObject* obj)
{
    return obj ? obj->property("session").toString() : QString();
}

} // namespace

class TestLogCore : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        qInstallMessageHandler(&hostHandler);
        LogCore::installOnce();
        LogCore::installOnce();   // idempotent
    }

    void chainsToPreviousHandler()
    {
        g_chained.clear();
        qCInfo(LogCore::instance()->category(QStringLiteral("chain.a"))) << "hello";
        QCOMPARE(g_chained.size(), 1);
        QCOMPARE(g_chained[0].type, QtInfoMsg);
        QCOMPARE(g_chained[0].category, QStringLiteral("chain.a"));
        QVERIFY(g_chained[0].msg.contains(QStringLiteral("hello")));
    }

    void categoryIsStableAndOwned()
    {
        // quirk #36: QLoggingCategory keeps the const char* — the registry must
        // own the UTF-8 for the process lifetime, also across reallocation.
        QLoggingCategory& a = LogCore::instance()->category(QStringLiteral("stable.alpha.beta"));
        for (int i = 0; i < 200; ++i)
            LogCore::instance()->category(QStringLiteral("filler.%1.long.name").arg(i));
        QLoggingCategory& again = LogCore::instance()->category(QStringLiteral("stable.alpha.beta"));
        QCOMPARE(&a, &again);
        QCOMPARE(QByteArray(a.categoryName()), QByteArray("stable.alpha.beta"));
    }

    void setRulesMerges()
    {
        auto* core = LogCore::instance();
        QLoggingCategory& r1 = core->category(QStringLiteral("rules.one"));
        QLoggingCategory& r2 = core->category(QStringLiteral("rules.two"));
        core->setRules(QStringLiteral("rules.one.info=false"));
        core->setRules(QStringLiteral("rules.two.info=false"));
        QVERIFY(!r1.isInfoEnabled());   // Qt's setFilterRules alone would drop this one
        QVERIFY(!r2.isInfoEnabled());
        core->setRules(QStringLiteral("rules.one.info=true"));   // repeated key overwrites
        QVERIFY(r1.isInfoEnabled());
        QVERIFY(!r2.isInfoEnabled());
        // A category created AFTER the rule is affected too.
        core->setRules(QStringLiteral("rules.late.debug=false"));
        QVERIFY(!core->category(QStringLiteral("rules.late")).isDebugEnabled());
    }

    void historyRecordsShape()
    {
        qCWarning(LogCore::instance()->category(QStringLiteral("hist.cat"))) << "ring me";
        const auto h = historyFor(QStringLiteral("hist.cat"));
        QCOMPARE(h.size(), 1);
        QCOMPARE(h[0].value(QStringLiteral("level")).toString(), QStringLiteral("wrn"));
        QVERIFY(h[0].value(QStringLiteral("msg")).toString().contains(QStringLiteral("ring me")));
        QVERIFY(h[0].value(QStringLiteral("time")).toLongLong() > 0);
        QVERIFY(!h[0].contains(QStringLiteral("origin")));   // historical six-key shape
    }

    void qmlCategoryIsInferredFromFile()
    {
        // Records in Qt's "qml" category with a local file URL are relabeled to
        // the file's basename; qrc:/ stays "qml".
        QMessageLogger("file:///tmp/infer-net.qml", 3, nullptr, "qml").info("from qml");
        QMessageLogger("qrc:/x/infer-qrc.qml", 4, nullptr, "qml").info("from qrc");
        const auto h = historyFor(QStringLiteral("infer-net"));
        QCOMPARE(h.size(), 1);
        QCOMPARE(h[0].value(QStringLiteral("line")).toInt(), 3);
        bool qrcStayedQml = false;
        for (const QVariantMap& m : historyFor(QStringLiteral("qml")))
            qrcStayedQml |= m.value(QStringLiteral("msg")).toString() == QStringLiteral("from qrc");
        QVERIFY(qrcStayedQml);
    }

    void syncAndDeferredBackends()
    {
        auto* core = LogCore::instance();
        core->flushNow();   // drain what earlier tests left pending (no loop ran yet)
        auto* sync = new RecordingBackend(false);
        auto* deferred = new RecordingBackend(true);
        sync->setFilter(QStringLiteral("fan"), QtWarningMsg);
        core->addBackend(sync);
        core->addBackend(deferred);
        core->addBackend(sync);   // re-add is a no-op
        QSignalSpy logged(core, &LogCore::logged);

        QLoggingCategory& fan = core->category(QStringLiteral("fan"));
        qCInfo(fan) << "filtered";
        qCWarning(fan) << "kept";
        QCOMPARE(sync->records.size(), 1);                 // synchronous, filtered
        QVERIFY(sync->records[0].msg.contains(QStringLiteral("kept")));
        QVERIFY(deferred->records.isEmpty());              // not before the flush

        QTRY_COMPARE(deferred->records.size(), 2);         // drained on the loop
        QVERIFY(logged.count() >= 1);

        core->removeBackend(sync);
        core->removeBackend(deferred);
    }

    void removeBackendDeletes()
    {
        auto* core = LogCore::instance();
        QPointer<RecordingBackend> b = new RecordingBackend(false);
        core->addBackend(b);
        core->removeBackend(b);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QVERIFY(b.isNull());
        RecordingBackend stranger(false);
        core->removeBackend(&stranger);   // never registered: no-op, not deleted
    }

    void injectEntersTheDispatchPlane()
    {
        auto* core = LogCore::instance();
        auto* b = new RecordingBackend(false);
        core->addBackend(b);
        g_chained.clear();

        core->inject(makeRecord(QStringLiteral("remote.dev"), QtWarningMsg, QStringLiteral("from afar")));
        QCOMPARE(b->msgs(), QStringList{ QStringLiteral("from afar") });
        QVERIFY(b->records[0].timestampMs > 0);            // stamped on the way in
        QCOMPARE(g_chained.size(), 1);
        QCOMPARE(g_chained[0].category, QStringLiteral("remote.dev"));
        QCOMPARE(historyFor(QStringLiteral("remote.dev")).size(), 1);
        core->removeBackend(b);
    }

    void originFilter()
    {
        auto* core = LogCore::instance();
        auto* b = new RecordingBackend(false);
        b->setOriginFilter(QStringLiteral("s1"));
        core->addBackend(b);
        core->inject(makeRecord(QStringLiteral("of"), QtInfoMsg, QStringLiteral("mine"), QStringLiteral("s1")));
        core->inject(makeRecord(QStringLiteral("of"), QtInfoMsg, QStringLiteral("theirs"), QStringLiteral("s2")));
        core->inject(makeRecord(QStringLiteral("of"), QtInfoMsg, QStringLiteral("host")));
        b->clearFilters();   // does NOT reset the origin scope
        core->inject(makeRecord(QStringLiteral("of"), QtInfoMsg, QStringLiteral("still theirs"), QStringLiteral("s2")));
        QCOMPARE(b->msgs(), QStringList{ QStringLiteral("mine") });
        core->removeBackend(b);
    }

    void muteChain()
    {
        auto* core = LogCore::instance();
        g_chained.clear();
        core->setMuteChain(true);
        QVERIFY(core->chainMuted());
        qCWarning(core->category(QStringLiteral("muted"))) << "quiet";
        core->setMuteChain(false);
        QVERIFY(g_chained.isEmpty());
        QCOMPARE(historyFor(QStringLiteral("muted")).size(), 1);   // ring still has it
    }

    void originsOffByDefault()
    {
        QVERIFY(!LogCore::trackingOrigins());
        qApp->setProperty("logOriginScope", QStringLiteral("ignored"));
        QVERIFY(LogCore::currentOrigin().isEmpty());
        qApp->setProperty("logOriginScope", QVariant());
    }

    void originFromScopeProperty()
    {
        auto* core = LogCore::instance();
        core->setTrackOrigins(true);
        qApp->setProperty("logOriginScope", QStringLiteral("scoped"));
        qCInfo(core->category(QStringLiteral("orig.scope"))) << "x";
        qApp->setProperty("logOriginScope", QVariant());
        const auto h = historyFor(QStringLiteral("orig.scope"));
        QCOMPARE(h.size(), 1);
        QCOMPARE(h[0].value(QStringLiteral("origin")).toString(), QStringLiteral("scoped"));
        core->setTrackOrigins(false);
    }

    void originFromResolverDuringDelivery()
    {
        auto* core = LogCore::instance();
        LogCore::setOriginResolver(&resolveBySessionProperty);
        core->setTrackOrigins(true);

        QObject sessionObj;
        sessionObj.setProperty("session", QStringLiteral("sess-A"));
        QObject hostObj;   // no session property → resolves empty, clears
        QLoggingCategory& cat = core->category(QStringLiteral("orig.event"));
        QTimer::singleShot(0, &sessionObj, [&cat] { qCInfo(cat) << "in session"; });
        QTimer::singleShot(0, &hostObj, [&cat] { qCInfo(cat) << "in host"; });
        QTRY_COMPARE(historyFor(QStringLiteral("orig.event")).size(), 2);

        const auto h = historyFor(QStringLiteral("orig.event"));
        QCOMPARE(h[0].value(QStringLiteral("origin")).toString(), QStringLiteral("sess-A"));
        QVERIFY(!h[1].contains(QStringLiteral("origin")));

        core->setTrackOrigins(false);
        LogCore::setOriginResolver(nullptr);
    }

    void recordMapRoundTrip()
    {
        LogRecord r = makeRecord(QStringLiteral("rt"), QtCriticalMsg, QStringLiteral("m"), QStringLiteral("o"));
        r.file = QStringLiteral("file:///a/b.qml");
        r.line = 9;
        r.timestampMs = 1234;
        const QVariantMap m = logRecordToMap(r);
        QCOMPARE(m.value(QStringLiteral("level")).toString(), QStringLiteral("err"));
        const LogRecord back = logRecordFromMap(m);
        QCOMPARE(back.type, r.type);
        QCOMPARE(back.category, r.category);
        QCOMPARE(back.file, r.file);
        QCOMPARE(back.line, r.line);
        QCOMPARE(back.msg, r.msg);
        QCOMPARE(back.timestampMs, r.timestampMs);
        QCOMPARE(back.origin, r.origin);

        QCOMPARE(logTypeFromLabel(QStringLiteral("warning")), QtWarningMsg);
        QCOMPARE(logTypeFromLabel(QStringLiteral("fatal")), QtCriticalMsg);   // never Fatal
        QCOMPARE(logTypeFromLabel(QStringLiteral("??"), QtInfoMsg), QtInfoMsg);
        QCOMPARE(logLevelLabel(QtDebugMsg), QStringLiteral("dbg"));
    }

    void fileBackendFormat()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("app.log"));
        auto* core = LogCore::instance();
        LogBackend* fb = core->fileBackend(path);
        fb->setFilter(QStringLiteral("fb"), QtWarningMsg);
        core->addBackend(fb);

        QLoggingCategory& cat = core->category(QStringLiteral("fb"));
        qCInfo(cat) << "dropped";
        qCWarning(cat).noquote() << "kept";
        LogRecord located = makeRecord(QStringLiteral("fb"), QtCriticalMsg, QStringLiteral("located"));
        located.file = QStringLiteral("file:///some/dir/view.qml");
        located.line = 7;
        core->inject(located);
        core->removeBackend(fb);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // closes the file

        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QStringList lines = QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 3);
        QCOMPARE(lines[0], QStringLiteral("# log opened"));
        const QRegularExpression ts(QStringLiteral(R"(^\[\d\d:\d\d:\d\d\.\d{3}\] )"));
        QVERIFY(ts.match(lines[1]).hasMatch());
        QVERIFY2(lines[1].endsWith(QStringLiteral("] [WRN] [fb] kept")), qPrintable(lines[1]));
        QVERIFY2(lines[2].endsWith(QStringLiteral("] [ERR] [fb] located  @ view.qml:7")), qPrintable(lines[2]));
    }
};

QTEST_GUILESS_MAIN(TestLogCore)
#include "tst_logcore.moc"

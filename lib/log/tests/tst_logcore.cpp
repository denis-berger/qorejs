// LogCore from plain C++. It is a process singleton, so each test uses its
// own category names and reads only what it logged.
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
#include <QThread>
#include <QTimer>
#include <QtTest>

#include <atomic>
#include <memory>

using namespace QoreLog;

namespace {

// Stands in for the host's handler that LogCore chains to.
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
    void finish(const QDeadlineTimer& deadline) override { finishedIn = deadline.remainingTime(); }
    QList<LogRecord> records;
    qint64 finishedIn = -1;

private:
    bool m_deferred;
};

// Says something about each record of the test.
class LoggingBackend : public LogBackend {
public:
    explicit LoggingBackend(const QString& name) : m_name(name) {}
    bool deferred() const override { return true; }
    void emitRecord(const LogRecord&) override
    {
        if (++seen < 100)
            qCInfo(LogCore::instance()->category(QStringLiteral("talk"))) << m_name;
    }
    int seen = 0;

private:
    QString m_name;
};

class ReportingBackend : public LogBackend {
public:
    void emitRecord(const LogRecord&) override
    {
        ++seen;
        report(QStringLiteral("it does not work"));
    }
    int seen = 0;
};

// Goes with its first record.
class OnceBackend : public LogBackend {
public:
    bool deferred() const override { return true; }
    void emitRecord(const LogRecord&) override
    {
        ++*seen;
        LogCore::instance()->removeBackend(this);
    }
    int* seen = nullptr;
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
        LogCore::installOnce();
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
        // quirk #36: the name must survive registry reallocation.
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

    // For Qt the last rule that matches wins.
    void setRulesKeepsTheOrder()
    {
        auto* core = LogCore::instance();
        for (int i = 0; i < 10; ++i) {
            const QString name = QStringLiteral("order%1").arg(i);
            core->setRules(name + QStringLiteral(".*.debug=false;") + name + QStringLiteral(".on.debug=true"));
            QVERIFY2(core->category(name + QStringLiteral(".on")).isDebugEnabled(), qPrintable(name));
        }
        // One that is set again counts as the last.
        core->setRules(QStringLiteral("order0.*.debug=false"));
        QVERIFY(!core->category(QStringLiteral("order0.on")).isDebugEnabled());
    }

    void namesAreUtf8()
    {
        const QString name = QString::fromUtf8("gr\xC3\xB6\xC3\x9F" "e");
        qCInfo(LogCore::instance()->category(name)) << "x";
        QCOMPARE(historyFor(name).size(), 1);
    }

    void historyFromANumber()
    {
        auto* core = LogCore::instance();
        const qint64 last = core->history().last().toMap().value(QStringLiteral("seq")).toLongLong();
        QVERIFY(core->history(last + 1).isEmpty());
        qCInfo(core->category(QStringLiteral("from"))) << "new";
        const QVariantList h = core->history(last + 1);
        QCOMPARE(h.size(), 1);
        QCOMPARE(h[0].toMap().value(QStringLiteral("seq")).toLongLong(), last + 1);
        QCOMPARE(core->history(-5).size(), core->history().size());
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

    // What a backend logs itself goes to the others, and not round and round.
    void backendsThatLog()
    {
        auto* core = LogCore::instance();
        core->flushNow();
        auto* a = new LoggingBackend(QStringLiteral("a"));
        auto* b = new LoggingBackend(QStringLiteral("b"));
        core->addBackend(a);
        core->addBackend(b);
        qCInfo(core->category(QStringLiteral("talk"))) << "start";
        QTest::qWait(50);
        // The start, and what the other one says about that.
        QCOMPARE(a->seen, 2);
        QCOMPARE(b->seen, 2);
        core->removeBackend(a);
        core->removeBackend(b);
    }

    // Its warning reaches the handlers and the ring, though Qt has none for a message
    // from inside a handler.
    void inlineBackendReports()
    {
        auto* core = LogCore::instance();
        auto* b = new ReportingBackend;
        core->addBackend(b);
        g_chained.clear();
        qCInfo(core->category(QStringLiteral("inl"))) << "x";
        QTRY_COMPARE(g_chained.size(), 2);
        QCOMPARE(g_chained[1].msg, QStringLiteral("it does not work"));
        QCOMPARE(b->seen, 1);
        core->removeBackend(b);
    }

    void removedWhileItDrains()
    {
        auto* core = LogCore::instance();
        core->flushNow();
        auto* b = new OnceBackend;
        core->addBackend(b);
        int seen = 0;
        b->seen = &seen;
        for (int i = 0; i < 5; ++i)
            qCInfo(core->category(QStringLiteral("once"))) << i;
        core->flushNow();
        QCOMPARE(seen, 1);
    }

    void addBackendFromAnotherThread()
    {
        auto* core = LogCore::instance();
        auto added = std::make_shared<std::atomic<LogBackend*>>(nullptr);
        QThread* thread = QThread::create([core, added] {
            auto* b = new RecordingBackend(false);
            core->addBackend(b);
            added->store(b);
        });
        thread->start();
        QVERIFY(thread->wait(3000));
        QVERIFY(added->load());
        QCOMPARE(added->load()->thread(), core->thread());
        qCInfo(core->category(QStringLiteral("thr"))) << "seen";
        QCOMPARE(static_cast<RecordingBackend*>(added->load())->records.size(), 1);
        core->removeBackend(added->load());
        delete thread;
    }

    void moreThanTheRingInOneTurn()
    {
        auto* core = LogCore::instance();
        core->flushNow();
        auto* b = new RecordingBackend(true);
        core->addBackend(b);
        core->setMuteChain(true);
        for (int i = 0; i < 5000; ++i)
            qCInfo(core->category(QStringLiteral("flood"))) << i;
        core->flushNow();
        core->setMuteChain(false);
        QCOMPARE(b->records.size(), 4097);
        QVERIFY2(b->records[0].msg.startsWith(QStringLiteral("904 records lost")), qPrintable(b->records[0].msg));
        core->removeBackend(b);
    }

    void finishReachesTheBackends()
    {
        auto* core = LogCore::instance();
        auto* b = new RecordingBackend(true);
        core->addBackend(b);
        qCInfo(core->category(QStringLiteral("fin"))) << "last";
        core->finish();
        QCOMPARE(b->records.size(), 1);
        QVERIFY(b->finishedIn > 0 && b->finishedIn <= 1000);
        core->removeBackend(b);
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

    void injectedTextCannotSteerTheTerminal()
    {
        auto* core = LogCore::instance();
        g_chained.clear();
        core->inject(makeRecord(QStringLiteral("re\x1bmote"), QtInfoMsg,
                                QStringLiteral("a\x1b[2J\tb\nc\u009b") + QChar(0)));
        QCOMPARE(g_chained.size(), 1);
        QCOMPARE(g_chained[0].category, QStringLiteral("re?mote"));
        QCOMPARE(g_chained[0].msg, QStringLiteral("a?[2J\tb\nc??"));
    }

    void unknownLevelIsMisuse()
    {
        static QStringList told;
        LogCore::setMisuseReporter([](const QObject*, const QString& what) { told << what; });
        RecordingBackend b(false);
        b.setFilter(QStringLiteral("n"), QStringLiteral("err"));
        b.setFilter(QStringLiteral("n"), QStringLiteral("wanr"));
        LogCore::setMisuseReporter(nullptr);
        QCOMPARE(told.size(), 1);
        QVERIFY(told[0].contains(QStringLiteral("'wanr'")));
        QVERIFY(!b.accepts(makeRecord(QStringLiteral("n"), QtWarningMsg, {})));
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
        qCWarning(cat).noquote() << "two\r\nlines\n[2026] [ERR] [fb] not one";
        core->removeBackend(fb);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // closes the file

        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QStringList lines = QString::fromUtf8(f.readAll()).split(u'\n', Qt::SkipEmptyParts);
        QCOMPARE(lines.size(), 6);
        const QString today = QDate::currentDate().toString(Qt::ISODate);
        QVERIFY(lines[0].startsWith(QStringLiteral("# log opened ") + today));
        const QRegularExpression ts(QStringLiteral(R"(^\[%1 \d\d:\d\d:\d\d\.\d{3}\] )").arg(today));
        QVERIFY(ts.match(lines[1]).hasMatch());
        QVERIFY2(lines[1].endsWith(QStringLiteral("] [WRN] [fb] kept")), qPrintable(lines[1]));
        QVERIFY2(lines[2].endsWith(QStringLiteral("] [ERR] [fb] located  @ view.qml:7")), qPrintable(lines[2]));
        // Only a record begins at the start of a line.
        QCOMPARE(lines[4], QStringLiteral("    lines"));
        QCOMPARE(lines[5], QStringLiteral("    [2026] [ERR] [fb] not one"));
    }

    void fullDiskIsReportedOnce()
    {
        if (!QFile::exists(QStringLiteral("/dev/full")))
            QSKIP("no /dev/full");
        auto* core = LogCore::instance();
        g_chained.clear();
        LogBackend* fb = core->fileBackend(QStringLiteral("/dev/full"));
        core->addBackend(fb);
        for (int i = 0; i < 3; ++i)
            qCInfo(core->category(QStringLiteral("full"))) << i;
        core->removeBackend(fb);
        int reports = 0;
        for (const Chained& c : std::as_const(g_chained))
            reports += c.type == QtWarningMsg && c.msg.contains(QStringLiteral("/dev/full"));
        QCOMPARE(reports, 1);
    }
};

QTEST_GUILESS_MAIN(TestLogCore)
#include "tst_logcore.moc"

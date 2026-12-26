#include <qorelog/log-filter.h>

#include <QtTest>

using QoreLog::LogFilter;
using QoreLog::LogRecord;

namespace {

LogRecord rec(const char* cat, QtMsgType type)
{
    LogRecord r;
    r.category = QString::fromLatin1(cat);
    r.type = type;
    return r;
}

} // namespace

class TestLogFilter : public QObject {
    Q_OBJECT

private slots:
    void acceptsAllByDefault()
    {
        LogFilter f;
        QVERIFY(f.accepts(rec("any", QtDebugMsg)));
        QVERIFY(f.accepts(rec("any", QtCriticalMsg)));
    }

    void unknownLevelChangesNothing()
    {
        LogFilter f;
        QVERIFY(f.setFilter(QStringLiteral("net"), QStringLiteral("err")));
        QVERIFY(!f.setFilter(QStringLiteral("net"), QStringLiteral("wanr")));
        QVERIFY(!f.setDefaultLevel(QStringLiteral("loud")));
        QVERIFY(!f.accepts(rec("net", QtWarningMsg)));
        QVERIFY(f.accepts(rec("db", QtDebugMsg)));
    }

    // Such a pattern can come from a client of NetworkBackend.
    void globWithManyStarsIsQuick()
    {
        LogFilter f;
        f.setDefaultLevel(QStringLiteral("off"));
        f.setFilter(QStringLiteral("a*").repeated(40) + u'b', QStringLiteral("dbg"));
        const QByteArray name(400, 'a');
        QElapsedTimer t;
        t.start();
        QVERIFY(!f.accepts(rec(name.constData(), QtInfoMsg)));
        QVERIFY(f.accepts(rec((name + 'b').constData(), QtInfoMsg)));
        QVERIFY2(t.elapsed() < 100, qPrintable(QString::number(t.elapsed())));
    }

    void exactKey()
    {
        LogFilter f;
        f.setFilter(QStringLiteral("net"), QStringLiteral("wrn"));
        QVERIFY(!f.accepts(rec("net", QtInfoMsg)));
        QVERIFY(f.accepts(rec("net", QtWarningMsg)));
        QVERIFY(f.accepts(rec("net", QtCriticalMsg)));
        QVERIFY(f.accepts(rec("db", QtDebugMsg)));      // other categories untouched
    }

    void severityIsRankedNotNumeric()
    {
        // QtInfoMsg (4) > QtWarningMsg (1) numerically.
        LogFilter f;
        f.setFilter(QStringLiteral("c"), QStringLiteral("wrn"));
        QVERIFY(!f.accepts(rec("c", QtInfoMsg)));
    }

    void globMatchesAcrossDots()
    {
        LogFilter f;
        f.setFilter(QStringLiteral("js.*"), QStringLiteral("err"));
        QVERIFY(!f.accepts(rec("js.net", QtWarningMsg)));
        QVERIFY(!f.accepts(rec("js.net.sub", QtWarningMsg)));
        QVERIFY(f.accepts(rec("js.net", QtCriticalMsg)));
        QVERIFY(f.accepts(rec("jsx", QtDebugMsg)));
    }

    void mostSpecificWins()
    {
        LogFilter f;
        f.setFilter(QStringLiteral("*"), QStringLiteral("err"));
        f.setFilter(QStringLiteral("js.*"), QStringLiteral("inf"));
        f.setFilter(QStringLiteral("js.net"), QStringLiteral("dbg"));
        QVERIFY(f.accepts(rec("js.net", QtDebugMsg)));     // exact beats globs
        QVERIFY(!f.accepts(rec("js.db", QtDebugMsg)));     // js.* beats *
        QVERIFY(f.accepts(rec("js.db", QtInfoMsg)));
        QVERIFY(!f.accepts(rec("other", QtWarningMsg)));   // only * matches
    }

    void equalSpecificityLastSetWins()
    {
        LogFilter f;
        f.setFilter(QStringLiteral("a*"), QStringLiteral("err"));
        f.setFilter(QStringLiteral("*b"), QStringLiteral("dbg"));
        QVERIFY(f.accepts(rec("ab", QtDebugMsg)));
    }

    void defaultLevelAndOff()
    {
        LogFilter f;
        f.setDefaultLevel(QStringLiteral("off"));
        f.setFilter(QStringLiteral("keep"), QStringLiteral("inf"));
        QVERIFY(!f.accepts(rec("drop", QtCriticalMsg)));
        QVERIFY(f.accepts(rec("keep", QtInfoMsg)));
        QVERIFY(!f.accepts(rec("keep", QtDebugMsg)));
    }

    void longFormsAndUnknownTokens()
    {
        LogFilter f;
        f.setFilter(QStringLiteral("a"), QStringLiteral("Warning"));
        QVERIFY(!f.accepts(rec("a", QtInfoMsg)));
        f.setFilter(QStringLiteral("a"), QStringLiteral("bogus"));   // ignored
        QVERIFY(!f.accepts(rec("a", QtInfoMsg)));
        f.setDefaultLevel(QStringLiteral("bogus"));                  // ignored
        QVERIFY(f.accepts(rec("b", QtDebugMsg)));
    }

    void qtMsgTypeOverloads()
    {
        LogFilter f;
        f.setFilter(QStringLiteral("net"), QtWarningMsg);
        f.setDefaultLevel(QtInfoMsg);
        QVERIFY(!f.accepts(rec("net", QtInfoMsg)));
        QVERIFY(f.accepts(rec("net", QtWarningMsg)));
        QVERIFY(!f.accepts(rec("db", QtDebugMsg)));
        QVERIFY(f.accepts(rec("db", QtInfoMsg)));
        f.setFilter(QStringLiteral("g.*"), QtCriticalMsg);
        QVERIFY(!f.accepts(rec("g.x", QtWarningMsg)));
    }

    void clearRestoresAcceptAll()
    {
        LogFilter f;
        f.setDefaultLevel(QStringLiteral("off"));
        f.setFilter(QStringLiteral("a"), QStringLiteral("err"));
        f.setFilter(QStringLiteral("b.*"), QStringLiteral("err"));
        f.clear();
        QVERIFY(f.accepts(rec("a", QtDebugMsg)));
        QVERIFY(f.accepts(rec("b.c", QtDebugMsg)));
        QVERIFY(f.accepts(rec("z", QtDebugMsg)));
    }

    void isACopyableValue()
    {
        LogFilter a;
        a.setFilter(QStringLiteral("x"), QStringLiteral("err"));
        LogFilter b = a;
        b.clear();
        QVERIFY(!a.accepts(rec("x", QtDebugMsg)));
        QVERIFY(b.accepts(rec("x", QtDebugMsg)));
    }
};

QTEST_APPLESS_MAIN(TestLogFilter)
#include "tst_logfilter.moc"

// The `Log` / `Log.Net` QML modules under a bare QQmlEngine (any QML host —
// no qorejs, no QtQuick): the singleton, Log.get() loggers incl. the lazy
// thunk, callbackBackend, Log.origin + the qmlEngine origin resolver, and the
// declarative NetworkBackend element.
#include <qorelog/log-core.h>
#ifdef QORELOG_HAVE_NET
#include <qorelog/network-backend.h>
#endif

#include <QQmlComponent>
#include <QQmlEngine>
#include <QScopedPointer>
#include <QTimer>
#include <QtTest>

using QoreLog::LogCore;

namespace {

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

} // namespace

class TestLogQml : public QObject {
    Q_OBJECT

private:
    QObject* create(QQmlEngine& engine, const QByteArray& qml)
    {
        QQmlComponent c(&engine);
        c.setData(qml, QUrl(QStringLiteral("file:///tst_logqml/test.qml")));
        QObject* o = c.create();
        if (!o)
            qWarning().noquote() << c.errorString();
        return o;
    }

private slots:
    void initTestCase()
    {
        m_engine.addImportPath(QStringLiteral(QORELOG_QML_DIR));
    }

    void loggerReachesTheCore()
    {
        QScopedPointer<QObject> o(create(m_engine, R"(
            import QtQml
            import Log
            QtObject {
                function go() { Log.get("qml.cat").inf("hello", 42, true) }
            })"));
        QVERIFY(o);
        QMetaObject::invokeMethod(o.get(), "go");
        const auto h = historyFor(QStringLiteral("qml.cat"));
        QCOMPARE(h.size(), 1);
        QCOMPARE(h[0].value(QStringLiteral("level")).toString(), QStringLiteral("inf"));
        QCOMPARE(h[0].value(QStringLiteral("msg")).toString(), QStringLiteral("hello 42 true"));
    }

    void lazyThunkIsGated()
    {
        QScopedPointer<QObject> o(create(m_engine, R"(
            import QtQml
            import Log
            QtObject {
                property int evaluated: 0
                function go(on) {
                    Log.setRules("qml.lazy.debug=" + on)
                    Log.get("qml.lazy").dbg(() => { evaluated++; return "v" })
                }
            })"));
        QVERIFY(o);
        QMetaObject::invokeMethod(o.get(), "go", Q_ARG(QVariant, false));
        QCOMPARE(o->property("evaluated").toInt(), 0);
        QMetaObject::invokeMethod(o.get(), "go", Q_ARG(QVariant, true));
        QCOMPARE(o->property("evaluated").toInt(), 1);
        QCOMPARE(historyFor(QStringLiteral("qml.lazy")).size(), 1);
    }

    void callbackBackend()
    {
        QScopedPointer<QObject> o(create(m_engine, R"(
            import QtQml
            import Log
            QtObject {
                property string got: ""
                property var cb: null
                function setup() {
                    cb = Log.callbackBackend(r => { got += r.level + ":" + r.msg + ";" })
                    cb.setDefaultLevel("off")
                    cb.setFilter("qml.cb", "wrn")
                    Log.addBackend(cb)
                }
                function go() {
                    Log.get("qml.cb").inf("no")
                    Log.get("qml.cb").wrn("yes")
                    Log.get("qml.other").err("other")
                }
                function teardown() { Log.removeBackend(cb) }
            })"));
        QVERIFY(o);
        QMetaObject::invokeMethod(o.get(), "setup");
        QMetaObject::invokeMethod(o.get(), "go");
        QCOMPARE(o->property("got").toString(), QString());   // deferred: next loop turn
        QTRY_COMPARE(o->property("got").toString(), QStringLiteral("wrn:yes;"));
        QMetaObject::invokeMethod(o.get(), "teardown");
    }

    void originFromEngineProperty()
    {
        QQmlEngine session;
        session.addImportPath(QStringLiteral(QORELOG_QML_DIR));
        session.setProperty("logOrigin", QStringLiteral("sess-Q"));
        QScopedPointer<QObject> o(create(session, R"(
            import QtQml
            import Log
            QtObject {
                property string origin: ""
                function go() { Log.trackOrigins(true); origin = Log.origin }
                function logNow() { Log.get("qml.origin").inf("async") }
                function stop() { Log.trackOrigins(false) }
            })"));
        QVERIFY(o);
        QMetaObject::invokeMethod(o.get(), "go");
        QCOMPARE(o->property("origin").toString(), QStringLiteral("sess-Q"));
        // An event delivered to an object `session` created (a queued call here;
        // a signal handler or callback in a served document) — no host frame
        // around it, so only the module's qmlEngine resolver can attribute it.
        // (A QML Timer is NOT such a case: it is driven by Qt's animation timer,
        // a host-owned object — the documented lossy-not-leaky limit.)
        QObject* obj = o.get();
        QTimer::singleShot(0, obj, [obj] { QMetaObject::invokeMethod(obj, "logNow"); });
        QTRY_COMPARE(historyFor(QStringLiteral("qml.origin")).size(), 1);
        QCOMPARE(historyFor(QStringLiteral("qml.origin"))[0].value(QStringLiteral("origin")).toString(),
                 QStringLiteral("sess-Q"));
        QMetaObject::invokeMethod(o.get(), "stop");
    }

#ifdef QORELOG_HAVE_NET
    void networkBackendElement()
    {
        QScopedPointer<QObject> o(create(m_engine, R"(
            import QtQml
            import Log
            import Log.Net
            NetworkBackend { host: "127.0.0.1"; port: 9; format: "json"; mode: "connect" }
            )"));
        QVERIFY(o);
        auto* nb = qobject_cast<QoreLog::NetworkBackend*>(o.get());
        QVERIFY(nb);
        QCOMPARE(nb->property("format").toString(), QStringLiteral("json"));
        QCOMPARE(nb->property("port").toInt(), 9);
    }
#endif

private:
    QQmlEngine m_engine;
};

QTEST_GUILESS_MAIN(TestLogQml)
#include "tst_logqml.moc"

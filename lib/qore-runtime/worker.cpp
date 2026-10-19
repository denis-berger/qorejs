#include "worker.h"

#include "esm-loader.h"
#include "event-tracker.h"
#include "exit.h"
#include "native-bindings.h"
#include "promise.h"
#include "require.h"
#include "timers.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSValue>
#include <QMetaObject>
#include <QMutex>
#include <QQmlEngine>
#include <QThread>

// -----------------------------------------------------------------------------

// Invoke JSON.parse in the engine's context. Returns undefined on parse error
// (callers should treat that as "no payload" — we never feed JSON.parse a
// string that didn't come from JSON.stringify, so errors are unexpected).
static QJSValue parseJsonInEngine(QQmlEngine& engine, const QString& json)
{
    QJSValue jsonGlobal = engine.globalObject().property(QStringLiteral("JSON"));
    QJSValue parseFn    = jsonGlobal.property(QStringLiteral("parse"));
    return parseFn.callWithInstance(jsonGlobal, { QJSValue(json) });
}

// -----------------------------------------------------------------------------

// Stringify a JS value using the engine's own JSON.stringify. Returns
// QString() (null) for non-serializable inputs (functions, undefined,
// cycles → V4 throws inside stringify). Caller decides how to surface this.
static QString stringifyInEngine(QJSEngine& engine, const QJSValue& data,
                                 QJSValue* errorOut)
{
    QJSValue jsonGlobal = engine.globalObject().property(QStringLiteral("JSON"));
    QJSValue stringify  = jsonGlobal.property(QStringLiteral("stringify"));
    QJSValue result     = stringify.callWithInstance(jsonGlobal, { data });
    if (result.isError()) {
        if (errorOut)
            *errorOut = result;
        return {};
    }
    if (result.isUndefined()) {
        return {};
    }
    return result.toString();
}

// -----------------------------------------------------------------------------
// WorkerInbox
// Lives in the worker thread. Main thread posts messages via
// QMetaObject::invokeMethod(inbox, "deliver", QueuedConnection, ...), which
// wakes the worker's event loop and dispatches into the worker's engine.

class WorkerInbox : public QObject {
    Q_OBJECT

public:
    explicit WorkerInbox(QQmlEngine* engine, QObject* parent = nullptr)
        : QObject(parent), m_engine(engine) {}

    Q_INVOKABLE void deliver(const QString& json) {
        QJSValue fn = m_engine->globalObject().property(QStringLiteral("onmessage"));
        if (!fn.isCallable()) return;
        QJSValue parsed = parseJsonInEngine(*m_engine, json);
        QJSValue args = m_engine->newArray(1);
        args.setProperty(0, parsed);
        fn.call({ args });
    }

private:
    QQmlEngine* m_engine;
};

// -----------------------------------------------------------------------------
// WorkerBridge
// Lives in the worker thread. The worker script calls bridge.send() which
// delivers a JSON string to the main thread via QMetaObject::invokeMethod.

class WorkerBridge : public QObject {
    Q_OBJECT

public:
    explicit WorkerBridge(JsWorker* parentWorker, QObject* parent = nullptr)
        : QObject(parent), m_parent(parentWorker) {}

    Q_INVOKABLE void send(const QString& json) {
        QMetaObject::invokeMethod(m_parent, "deliverToMain",
                                  Qt::QueuedConnection,
                                  Q_ARG(QString, json));
    }

private:
    JsWorker* m_parent;
};

// -----------------------------------------------------------------------------
// JsWorker

thread_local EventTracker* JsWorker::s_tracker = nullptr;
std::function<void(QQmlEngine&, EventTracker&)> JsWorker::s_registrar;

// -----------------------------------------------------------------------------

JsWorker::JsWorker(const QString& scriptPath)
    : QObject(nullptr)
    , m_scriptPath(scriptPath)
{
    if (s_tracker) {
        s_tracker->retain();
        m_retainedTracker = true;
    }
    m_thread = new QThread(this);
    QString scriptPathCopy = scriptPath;
    JsWorker* self = this;

    connect(m_thread, &QThread::started, m_thread, [self, scriptPathCopy]() {
        QQmlEngine engine;
        EventTracker tracker(&engine);
        QEventLoop loop;

        // Auto-quit on this worker exits the local loop, not the main app.
        tracker.setQuitFn([&loop]() { loop.quit(); });

        auto global = engine.globalObject();

        QFileInfo fi(scriptPathCopy);
        QJSValue argv = engine.newArray(1);
        argv.setProperty(0, fi.absoluteFilePath());
        global.setProperty(QStringLiteral("argv"), argv);
        global.setProperty(QStringLiteral("__filename"), fi.absoluteFilePath());
        global.setProperty(QStringLiteral("__dirname"),  fi.absolutePath());

        installExit(engine, tracker);
        installTimers(engine, tracker);
        installPromise(engine, tracker);

        // Mirror the host's QML import paths onto the worker engine so the
        // `qore:` require loader (and `import Qore.*`) resolves the dlopen'd
        // binding plugins in this thread too — registration is per-engine, but
        // the .so is already mapped, so the second load is a cheap refcount
        // bump. Without this a worker's `require('qore:sql')` couldn't find the
        // plugin (the worker engine starts with no extra import paths).
        addHostImportPaths(engine);

        auto* requireHost = new RequireHost(engine, &engine);
        requireHost->setTracker(&tracker);
        installRequire(engine, *requireHost, fi.absolutePath());

        auto* esmLoader = new ModuleLoader(engine, &engine);

        esmLoader->setRequireHost(requireHost);   // quirk #39 guard
        installEsmLoader(engine, *esmLoader, fi.absolutePath());

        if (s_registrar)
            s_registrar(engine, tracker);

        // Worker is a host primitive registered by the host (qore-runtime), not
        // by registerQtBindings; mirror that here so this worker engine has it.
        JsWorker::s_tracker = &tracker;
        global.setProperty("Worker", engine.newQMetaObject(&JsWorker::staticMetaObject));

        // Worker-side postMessage: bridge to main thread.
        auto* bridge = new WorkerBridge(self, &engine);
        QQmlEngine::setObjectOwnership(bridge, QQmlEngine::CppOwnership);
        QJSValue bridgeJs = engine.newQObject(bridge);

        QJSValue postMsgFactory = engine.evaluate(QStringLiteral(R"JS(
            (function(bridge){
                return function postMessage(data) {
                    bridge.send(JSON.stringify(data));
                };
            })
        )JS"));
        QJSValue postMsgFn = postMsgFactory.call({ bridgeJs });
        global.setProperty(QStringLiteral("postMessage"), postMsgFn);
        global.setProperty(QStringLiteral("onmessage"), QJSValue::UndefinedValue);

        // Inbox for main→worker messages.
        auto* inbox = new WorkerInbox(&engine, &engine);
        self->setWorkerHandles(inbox, &loop);

        // Load the script.
        QString suffix = fi.suffix().toLower();
        if (suffix == "mjs") {
            engine.importModule(fi.absoluteFilePath());
        } else {
            QFile f(scriptPathCopy);
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                QString src = QString::fromUtf8(f.readAll());
                f.close();
                if (src.startsWith("#!")) {
                    int nl = src.indexOf('\n');
                    src = "//" + src.mid(2, nl >= 0 ? nl - 2 : src.size() - 2)
                          + (nl >= 0 ? src.mid(nl) : QString());
                }
                engine.evaluate(src, fi.absoluteFilePath());
            }
        }

        // A worker that registered an onmessage handler is a long-lived
        // message actor (Web Worker semantics): it must stay alive for inbound
        // messages until terminate(), NOT idle-quit when its top level
        // finishes. Model the handler as an implicit async consumer by
        // retaining the tracker, so the idle auto-quit can't fire mid-
        // conversation (a race that dropped messages under load — the worker's
        // 5 ms idle-quit firing before the next deliver was processed). Fire-
        // and-forget workers (no handler) still auto-quit once their async
        // work drains; terminate() ends the loop directly via m_loop->quit().
        if (global.property(QStringLiteral("onmessage")).isCallable())
            tracker.retain();

        tracker.topLevelFinished();
        loop.exec();

        // Tear-down: stop accepting messages BEFORE the engine is destroyed.
        self->setWorkerHandles(nullptr, nullptr);
    });

    m_thread->start();
}

// -----------------------------------------------------------------------------

JsWorker::~JsWorker()
{
    if (m_thread) {
        if (m_thread->isRunning()) {
            terminate();
            m_thread->wait(2000);
            if (m_thread->isRunning())
                m_thread->terminate();
        }
        delete m_thread;
    }
    releaseTrackerOnce();
}

// -----------------------------------------------------------------------------

void JsWorker::releaseTrackerOnce()
{
    if (m_retainedTracker && s_tracker) {
        s_tracker->release();
        m_retainedTracker = false;
    }
}

// -----------------------------------------------------------------------------

QJSValue JsWorker::onmessage() const
{
    return m_onmessage;
}

// -----------------------------------------------------------------------------

void JsWorker::setOnmessage(const QJSValue& fn)
{
    m_onmessage = fn;
}

// -----------------------------------------------------------------------------

void JsWorker::postMessage(const QJSValue& data)
{
    if (m_terminated)
        return;

    QJSEngine* engine = qjsEngine(this);
    if (!engine)
        return;

    QJSValue err;
    QString json = stringifyInEngine(*engine, data, &err);
    if (!err.isUndefined()) {
        engine->throwError(err);
        return;
    }
    if (json.isNull()) {
        engine->throwError(QJSValue::TypeError,
            QStringLiteral("Worker.postMessage: payload is not JSON-serializable"));
        return;
    }

    QMutexLocker lock(&m_mutex);
    if (m_inbox) {
        QMetaObject::invokeMethod(m_inbox, "deliver",
                                  Qt::QueuedConnection,
                                  Q_ARG(QString, json));
    } else {
        // Worker engine isn't bootstrapped yet — queue and flush in
        // setWorkerHandles once the inbox exists.
        m_pending.append(json);
    }
}

// -----------------------------------------------------------------------------

void JsWorker::terminate()
{
    m_terminated = true;
    {
        QMutexLocker lock(&m_mutex);
        if (m_loop) {
            // QEventLoop::quit() forwards to the dispatcher's interrupt(),
            // which is implemented with atomic ops — safe to call across
            // threads.
            m_loop->quit();
        }
    }
    releaseTrackerOnce();
}

// -----------------------------------------------------------------------------

void JsWorker::setWorkerHandles(QObject* inbox, QEventLoop* loop)
{
    QMutexLocker lock(&m_mutex);
    m_inbox = inbox;
    m_loop  = loop;
    if (inbox && !m_pending.isEmpty()) {
        for (const auto& json : m_pending) {
            QMetaObject::invokeMethod(inbox, "deliver",
                                      Qt::QueuedConnection,
                                      Q_ARG(QString, json));
        }
        m_pending.clear();
    }
}

// -----------------------------------------------------------------------------

void JsWorker::deliverToMain(const QString& json)
{
    if (m_terminated)
        return;
    if (!m_onmessage.isCallable())
        return;

    QJSEngine* engine = qjsEngine(this);
    if (!engine)
        return;

    QJSValue jsonGlobal = engine->globalObject().property(QStringLiteral("JSON"));
    QJSValue parseFn    = jsonGlobal.property(QStringLiteral("parse"));
    QJSValue parsed = parseFn.callWithInstance(jsonGlobal, { QJSValue(json) });
    QJSValue args = engine->newArray(1);
    args.setProperty(0, parsed);
    m_onmessage.call({ args });
}

#include "worker.moc"

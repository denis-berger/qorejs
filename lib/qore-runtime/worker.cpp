#include "worker.h"

#include "esm-loader.h"
#include "event-tracker.h"
#include "hard-exit.h"
#include "exit.h"
#include "native-bindings.h"
#include "promise.h"
#include "register-all.h"
#include "require.h"
#include "runner.h"
#include "runtime-setup.h"
#include "timers.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSValue>
#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QQmlEngine>
#include <QStringList>
#include <QThread>

#include <atomic>
#include <functional>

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
static QString stringifyInEngine(QJSEngine& engine, JsCaller& call,
                                 const QJSValue& data, JsOutcome* outcome)
{
    QJSValue jsonGlobal = engine.globalObject().property(QStringLiteral("JSON"));
    *outcome = call(jsonGlobal.property(QStringLiteral("stringify")), { data });
    if (outcome->threw || outcome->value.isUndefined())
        return {};
    return outcome->value.toString();
}

// -----------------------------------------------------------------------------
// Link — the state both threads share, guarded by its mutex. The owner pointer
// is cleared by ~JsWorker, the worker-side pointers by the worker thread before
// its engine goes; whoever reads one holds the mutex while using it.

struct WorkerError {
    QString message;
    QString stack;
    QString text;       // both, and the script, to be printed
};

struct JsWorker::Link {
    QMutex      mutex;
    JsWorker*   owner      = nullptr;   // lives in the creating thread
    QQmlEngine* engine     = nullptr;   // worker thread, as are the next two
    QObject*    inbox      = nullptr;
    QEventLoop* loop       = nullptr;
    QStringList pending;                // posted before the inbox existed
    QList<WorkerError> errors;          // for the owner to take
    bool        started    = false;     // the inbox exists, or has existed
    bool        terminated = false;

    void report(const WorkerError& error);
};

// -----------------------------------------------------------------------------

// The owner decides what becomes of it, in its own thread: the script that made the
// worker may set `onerror` only after the worker has failed.
void JsWorker::Link::report(const WorkerError& error)
{
    QMutexLocker lock(&mutex);
    if (owner && !terminated) {
        errors.append(error);
        QMetaObject::invokeMethod(owner, [w = owner] { w->takeErrors(); }, Qt::QueuedConnection);
    } else {
        lock.unlock();
        qWarning("%s", qPrintable(error.text));
    }
}

// A worker has no console of its own to show a stack on; name the script.
static void reportWorkerError(JsWorker::Link& link, const QString& script,
                              const JsOutcome& outcome)
{
    if (qorejs::hardExitCode(outcome.value) >= 0)
        return;                 // process() --help: an exit is on its way
    const QString text = outcome.describe();
    link.report({ outcome.summary(), text.section(u'\n', 1),
                  QStringLiteral("Worker %1: uncaught %2").arg(script, text) });
}

// -----------------------------------------------------------------------------
// WorkerInbox
// Lives in the worker thread. The creating thread posts messages through its
// queued deliver(), which runs in the worker's event loop and engine.

class WorkerInbox : public QObject {
    Q_OBJECT

public:
    WorkerInbox(QQmlEngine* engine, const QString& script,
                std::shared_ptr<JsWorker::Link> link)
        : QObject(engine), m_engine(engine), m_call(*engine), m_script(script),
          m_link(std::move(link)) {}

    Q_INVOKABLE void deliver(const QString& json) {
        QJSValue fn = m_engine->globalObject().property(QStringLiteral("onmessage"));
        if (!fn.isCallable()) return;
        QJSValue parsed = parseJsonInEngine(*m_engine, json);
        QJSValue args = m_engine->newArray(1);
        args.setProperty(0, parsed);
        const JsOutcome result = m_call(fn, { args });
        if (result.threw && !m_engine->isInterrupted())
            reportWorkerError(*m_link, m_script, result);
    }

private:
    QQmlEngine* m_engine;
    JsCaller    m_call;
    QString     m_script;
    std::shared_ptr<JsWorker::Link> m_link;
};

// -----------------------------------------------------------------------------
// WorkerBridge
// Lives in the worker thread. The worker script's postMessage() calls send(),
// which queues the JSON to the creating thread.

class WorkerBridge : public QObject {
    Q_OBJECT

public:
    using Deliver = std::function<void(const QString&)>;
    WorkerBridge(Deliver deliver, QObject* parent)
        : QObject(parent), m_deliver(std::move(deliver)) {}

    Q_INVOKABLE void send(const QString& json) { m_deliver(json); }

private:
    Deliver m_deliver;
};

// -----------------------------------------------------------------------------
// Runs a function as the thread. (QThread::create() does the same, but is not
// there in a Qt built without threads, as for single-threaded WebAssembly.)

class WorkerThread : public QThread {
public:
    explicit WorkerThread(std::function<void()> fn) : m_fn(std::move(fn)) {}

protected:
    void run() override { m_fn(); }

private:
    std::function<void()> m_fn;
};

// -----------------------------------------------------------------------------
// The worker thread's whole life.

static void runWorker(const std::shared_ptr<JsWorker::Link>& link,
                      const QString& scriptPath,
                      const WorkerBridge::Deliver& deliver)
{
    // Declared before the engine: whatever the engine still holds at teardown
    // (a timer, a socket) releases the tracker from its destructor.
    EventTracker tracker;
    QQmlEngine engine;
    QEventLoop loop;

    // Auto-quit on this worker exits the local loop, not the main app.
    tracker.setQuitFn([&loop]() { loop.quit(); });

    auto global = engine.globalObject();

    const QFileInfo fi(scriptPath);
    const QString absPath = fi.absoluteFilePath();
    QJSValue argv = engine.newArray(1);
    argv.setProperty(0, absPath);
    global.setProperty(QStringLiteral("argv"), argv);
    global.setProperty(QStringLiteral("__filename"), absPath);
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
    aliasSingletons(engine);

    auto* requireHost = new RequireHost(engine, &engine);
    requireHost->setTracker(&tracker);
    installRequire(engine, *requireHost, fi.absolutePath());

    auto* esmLoader = new ModuleLoader(engine, &engine);
    esmLoader->setRequireHost(requireHost);   // quirk #39 guard
    installEsmLoader(engine, *esmLoader);

    registerQtBindings(engine, tracker);

    // Worker is a host primitive registered by the host (qore-runtime), not
    // by registerQtBindings; mirror that here so this worker engine has it.
    JsWorker::s_tracker = &tracker;
    global.setProperty("Worker", engine.newQMetaObject(&JsWorker::staticMetaObject));

    // Worker-side postMessage: bridge to the creating thread.
    auto* bridge = new WorkerBridge(deliver, &engine);
    QQmlEngine::setObjectOwnership(bridge, QQmlEngine::CppOwnership);
    QJSValue postMsgFactory = engine.evaluate(QStringLiteral(R"JS(
        (function(bridge){
            return function postMessage(data) {
                var json = JSON.stringify(data);
                if (json === undefined)
                    throw new TypeError("postMessage: payload is not JSON-serializable");
                bridge.send(json);
            };
        })
    )JS"));
    global.setProperty(QStringLiteral("postMessage"),
                       postMsgFactory.call({ engine.newQObject(bridge) }));
    global.setProperty(QStringLiteral("onmessage"), QJSValue::UndefinedValue);

    // Open the inbox, unless terminate() came first.
    auto* inbox = new WorkerInbox(&engine, absPath, link);
    {
        QMutexLocker lock(&link->mutex);
        if (link->terminated)
            return;
        link->engine = &engine;
        link->inbox  = inbox;
        link->loop   = &loop;
        link->started = true;
        for (const auto& json : std::as_const(link->pending)) {
            QMetaObject::invokeMethod(inbox, "deliver", Qt::QueuedConnection,
                                      Q_ARG(QString, json));
        }
        link->pending.clear();
    }

    // Load the script.
    JsOutcome result;
    if (fi.suffix().compare(QLatin1String("mjs"), Qt::CaseInsensitive) == 0) {
        result = importJs(engine, absPath);
    } else {
        QFile f(scriptPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QByteArray src = f.readAll();
            f.close();
            maskShebang(src);
            requireHost->setMainScript(absPath);
            result = evaluateJs(engine, QString::fromUtf8(src), absPath);
        } else {
            const QString what = QStringLiteral("cannot open %1: %2").arg(absPath, f.errorString());
            link->report({ what, {}, QStringLiteral("Worker: ") + what });
        }
    }
    if (result.threw && !engine.isInterrupted())
        reportWorkerError(*link, absPath, result);

    // A worker that registered an onmessage handler is a long-lived
    // message actor (Web Worker semantics): it must stay alive for inbound
    // messages until terminate(), NOT idle-quit when its top level
    // finishes. Model the handler as an implicit async consumer by
    // retaining the tracker, so the idle auto-quit can't fire mid-
    // conversation (a race that dropped messages under load — the worker's
    // 5 ms idle-quit firing before the next deliver was processed). Fire-
    // and-forget workers (no handler) still auto-quit once their async
    // work drains; terminate() ends the loop directly.
    if (global.property(QStringLiteral("onmessage")).isCallable())
        tracker.retain();

    tracker.topLevelFinished();
    loop.exec();

    // Tear-down: stop accepting messages BEFORE the engine is destroyed.
    {
        QMutexLocker lock(&link->mutex);
        link->engine = nullptr;
        link->inbox  = nullptr;
        link->loop   = nullptr;
    }
    JsWorker::stopAll(&engine);   // workers this one started
}

// -----------------------------------------------------------------------------
// JsWorker

thread_local EventTracker* JsWorker::s_tracker = nullptr;

namespace {
thread_local QList<JsWorker*> t_workers;   // created on this thread, not yet deleted
std::atomic<int> g_abandoned { 0 };
}

// -----------------------------------------------------------------------------

JsWorker::JsWorker(const QString& scriptPath)
    : QObject(nullptr)
    , m_link(std::make_shared<Link>())
{
    m_link->owner = this;
    t_workers.append(this);

    if (s_tracker) {
        s_tracker->retain();
        m_retainedTracker = true;
    }
    // Not GcPin: that hands an object back to an owner it already has, and one
    // under construction has none yet. onThreadFinished() gives it to the GC.
    QQmlEngine::setObjectOwnership(this, QQmlEngine::CppOwnership);

    // The function IS the thread's run(). A lambda connected to started() with
    // an object of the creating thread as context would run over there.
    auto link = m_link;
    m_thread = new WorkerThread([link, scriptPath] {
        runWorker(link, scriptPath, [link](const QString& json) {
            QMutexLocker lock(&link->mutex);
            if (JsWorker* owner = link->owner; owner && !link->terminated) {
                QMetaObject::invokeMethod(owner, [owner, json] {
                    owner->deliverToMain(json);
                }, Qt::QueuedConnection);
            }
        });
    });
    connect(m_thread, &QThread::finished, this, &JsWorker::onThreadFinished);
#if QT_CONFIG(thread)
    m_thread->start();
#else
    qWarning("Worker: not available, this Qt is built without threads");
    QMetaObject::invokeMethod(this, &JsWorker::onThreadFinished, Qt::QueuedConnection);
#endif
}

// -----------------------------------------------------------------------------

JsWorker::~JsWorker()
{
    join(QDeadlineTimer(2000));
    t_workers.removeOne(this);
}

// -----------------------------------------------------------------------------

void JsWorker::join(const QDeadlineTimer& deadline)
{
    if (!m_thread)
        return;
    terminate();
    {
        QMutexLocker lock(&m_link->mutex);
        m_link->owner = nullptr;
    }
    // terminate() stops JavaScript; only a blocking native call can hold the
    // thread now. Killing it there would leave locks held, so let it go.
    if (m_thread->wait(deadline)) {
        delete m_thread;
    } else {
        qWarning("Worker: thread still busy in a native call, abandoned");
        ++g_abandoned;
        connect(m_thread, &QThread::finished, m_thread, [t = m_thread] {
            --g_abandoned;
            t->deleteLater();
        });
    }
    m_thread = nullptr;
    takeErrors(true);       // those the event loop did not come to
}

// -----------------------------------------------------------------------------

void JsWorker::stopAll(QJSEngine* engine)
{
    QList<JsWorker*> mine;
    for (JsWorker* w : std::as_const(t_workers)) {
        if (qjsEngine(w) == engine)
            mine.append(w);
    }
    for (JsWorker* w : std::as_const(mine))
        w->terminate();   // all at once, so they stop side by side
    const QDeadlineTimer deadline(2000);
    for (JsWorker* w : std::as_const(mine)) {
        w->join(deadline);
        delete w;
    }
}

// -----------------------------------------------------------------------------

int JsWorker::abandonedThreads()
{
    return g_abandoned;
}

// -----------------------------------------------------------------------------

void JsWorker::releaseTrackerOnce()
{
    if (m_retainedTracker && s_tracker) {
        m_retainedTracker = false;
        s_tracker->release();
    }
}

// -----------------------------------------------------------------------------

void JsWorker::onThreadFinished()
{
    takeErrors();
    releaseTrackerOnce();
    // Every message is in by now. The handler usually refers to the worker, and
    // a cycle through a C++-held value is one the GC cannot see.
    m_onmessage = m_onerror = QJSValue();
    QQmlEngine::setObjectOwnership(this, QQmlEngine::JavaScriptOwnership);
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
    QJSEngine* engine = qjsEngine(this);
    if (!engine)
        return;

    JsOutcome outcome;
    const QString json = stringifyInEngine(*engine, call(*engine), data, &outcome);
    if (outcome.threw) {
        engine->throwError(outcome.value);
        return;
    }
    if (json.isNull()) {
        engine->throwError(QJSValue::TypeError,
            QStringLiteral("Worker.postMessage: payload is not JSON-serializable"));
        return;
    }

    QMutexLocker lock(&m_link->mutex);
    if (m_link->terminated)
        return;
    if (m_link->inbox) {
        QMetaObject::invokeMethod(m_link->inbox, "deliver",
                                  Qt::QueuedConnection,
                                  Q_ARG(QString, json));
    } else if (!m_link->started) {
        m_link->pending.append(json);   // flushed once the inbox exists
    }
}

// -----------------------------------------------------------------------------

void JsWorker::terminate()
{
    {
        QMutexLocker lock(&m_link->mutex);
        m_link->terminated = true;
        m_link->pending.clear();
        if (m_link->engine) {
            // Abort running JavaScript, then leave the loop. quit() is queued:
            // called directly, it is lost if exec() has not been entered yet.
            m_link->engine->setInterrupted(true);
            QMetaObject::invokeMethod(m_link->loop, &QEventLoop::quit,
                                      Qt::QueuedConnection);
        }
    }
    releaseTrackerOnce();
}

// -----------------------------------------------------------------------------

void JsWorker::deliverToMain(const QString& json)
{
    {
        QMutexLocker lock(&m_link->mutex);
        if (m_link->terminated)
            return;   // queued before terminate()
    }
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
    const JsOutcome result = call(*engine)(m_onmessage, { args });
    if (result.threw) {
        qWarning("Uncaught exception in Worker onmessage handler: %s",
                 qPrintable(result.describe()));
    }
}

// -----------------------------------------------------------------------------

void JsWorker::takeErrors(bool print)
{
    QList<WorkerError> errors;
    {
        QMutexLocker lock(&m_link->mutex);
        errors.swap(m_link->errors);
        print = print || m_link->terminated;
    }
    QJSEngine* engine = qjsEngine(this);
    for (const WorkerError& error : std::as_const(errors)) {
        if (print || !engine || !m_onerror.isCallable()) {
            qWarning("%s", qPrintable(error.text));
            continue;
        }
        QJSValue what = engine->newObject();
        what.setProperty(QStringLiteral("message"), error.message);
        what.setProperty(QStringLiteral("stack"), error.stack);
        QJSValue args = engine->newArray(1);
        args.setProperty(0, what);
        const JsOutcome result = call(*engine)(m_onerror, { args });
        if (result.threw)
            qWarning("Uncaught exception in Worker onerror handler: %s",
                     qPrintable(result.describe()));
    }
}

// -----------------------------------------------------------------------------

JsCaller& JsWorker::call(QJSEngine& engine)
{
    if (!m_call)
        m_call.emplace(engine);
    return *m_call;
}

#include "worker.moc"

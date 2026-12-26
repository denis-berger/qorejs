#include "timers.h"
#include "event-tracker.h"
#include "hard-exit.h"

#include <QQmlEngine>
#include <QTimer>

// -----------------------------------------------------------------------------

Timers::Timers(QQmlEngine& engine, EventTracker& tracker, QObject* parent)
    : QObject(parent)
    , m_engine(engine)
    , m_tracker(tracker)
    , m_call(engine)
{
}

// -----------------------------------------------------------------------------

Timers::~Timers()
{
    for (qsizetype i = 0; i < m_entries.size(); ++i)
        m_tracker.release();
}

// -----------------------------------------------------------------------------

int Timers::setTimeout(QJSValue fn, int ms)
{
    return schedule(fn, ms, /*repeating=*/false);
}

// -----------------------------------------------------------------------------

int Timers::setInterval(QJSValue fn, int ms)
{
    return schedule(fn, ms, /*repeating=*/true);
}

// -----------------------------------------------------------------------------

void Timers::clearTimeout(int handle)
{
    cancel(handle);
}

// -----------------------------------------------------------------------------

void Timers::clearInterval(int handle)
{
    cancel(handle);
}

// -----------------------------------------------------------------------------

int Timers::schedule(QJSValue fn, int ms, bool repeating)
{
    if (!fn.isCallable()) {
        m_engine.throwError(QJSValue::TypeError,
                            QStringLiteral("timer callback is not callable"));
        return 0;
    }
    if (ms < 0)
        ms = 0;

    int handle = m_nextHandle++;
    auto* t = new QTimer(this);
    t->setSingleShot(!repeating);
    t->setInterval(ms);

    m_entries.insert(handle, Entry{ t, fn, repeating });
    m_tracker.retain();

    connect(t, &QTimer::timeout, this, [this, handle]{ fire(handle); });
    t->start();
    return handle;
}

// -----------------------------------------------------------------------------

void Timers::cancel(int handle)
{
    auto it = m_entries.find(handle);
    if (it == m_entries.end())
        return;
    it->timer->stop();
    it->timer->deleteLater();
    m_entries.erase(it);
    m_tracker.release();
}

// -----------------------------------------------------------------------------

void Timers::fire(int handle)
{
    auto it = m_entries.find(handle);
    if (it == m_entries.end())
        return;

    QJSValue fn = it->fn;
    bool repeating = it->repeating;

    if (!repeating) {
        it->timer->deleteLater();
        m_entries.erase(it);
        m_tracker.release();
    }

    const JsOutcome result = m_call(fn);
    if (result.threw && qorejs::hardExitCode(result.value) < 0) {
        qWarning("Uncaught exception in timer callback: %s",
                 qPrintable(result.summary()));
    }
}

// -----------------------------------------------------------------------------

void installTimers(QQmlEngine& engine, EventTracker& tracker)
{
    auto* timers = new Timers(engine, tracker, &engine);
    QJSValue timersJs = engine.newQObject(timers);
    auto global = engine.globalObject();

    // Wrap user callbacks so extra args after (fn, ms, ...) are forwarded
    // on each fire — matches Node/browser setTimeout(fn, ms, a, b, ...). A
    // callback that is no function goes through as it is, to be refused in
    // schedule(). A delay beyond QTimer's int waits as long as it can (24.8
    // days); `ms|0` would wrap it around and fire at once.
    QJSValue factory = engine.evaluate(QStringLiteral(
        "(function(t){"
        "  function bind(fn, args) {"
        "    return args.length && typeof fn === 'function'"
        "      ? function(){ fn.apply(undefined, args); } : fn;"
        "  }"
        "  function delay(ms) { return Math.min(+ms || 0, 0x7fffffff)|0; }"
        "  return {"
        "  setTimeout: function(fn, ms){"
        "    var args = Array.prototype.slice.call(arguments, 2);"
        "    return t.setTimeout(bind(fn, args), delay(ms));"
        "  },"
        "  setInterval: function(fn, ms){"
        "    var args = Array.prototype.slice.call(arguments, 2);"
        "    return t.setInterval(bind(fn, args), delay(ms));"
        "  },"
        "  clearTimeout:  function(h){ t.clearTimeout(h|0); },"
        "  clearInterval: function(h){ t.clearInterval(h|0); }"
        "}; })"
    ));
    QJSValue api = factory.call({ timersJs });
    for (const auto& name : { "setTimeout", "setInterval",
                              "clearTimeout", "clearInterval" }) {
        global.setProperty(name, api.property(name));
    }
}

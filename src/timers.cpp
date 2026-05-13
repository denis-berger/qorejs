#include "timers.h"

#include "event_tracker.h"

#include <QQmlEngine>
#include <QTimer>

Timers::Timers(QQmlEngine& engine, EventTracker& tracker, QObject* parent)
    : QObject(parent), m_engine(engine), m_tracker(tracker) {}

int Timers::setTimeout(QJSValue fn, int ms) {
    return schedule(fn, ms, /*repeating=*/false);
}

int Timers::setInterval(QJSValue fn, int ms) {
    return schedule(fn, ms, /*repeating=*/true);
}

void Timers::clearTimeout(int handle)  { cancel(handle); }
void Timers::clearInterval(int handle) { cancel(handle); }

int Timers::schedule(QJSValue fn, int ms, bool repeating) {
    if (!fn.isCallable()) {
        m_engine.throwError(QJSValue::TypeError,
                            QStringLiteral("timer callback is not callable"));
        return 0;
    }
    if (ms < 0) ms = 0;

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

void Timers::cancel(int handle) {
    auto it = m_entries.find(handle);
    if (it == m_entries.end()) return;
    it->timer->stop();
    it->timer->deleteLater();
    m_entries.erase(it);
    m_tracker.release();
}

void Timers::fire(int handle) {
    auto it = m_entries.find(handle);
    if (it == m_entries.end()) return;

    QJSValue fn = it->fn;
    bool repeating = it->repeating;

    if (!repeating) {
        it->timer->deleteLater();
        m_entries.erase(it);
        m_tracker.release();
    }

    QJSValue result = fn.call();
    if (result.isError()) {
        qWarning("Uncaught exception in timer callback: %s",
                 qPrintable(result.toString()));
    }
}

void installTimers(QQmlEngine& engine, EventTracker& tracker) {
    auto* timers = new Timers(engine, tracker, &engine);
    QJSValue timersJs = engine.newQObject(timers);
    auto global = engine.globalObject();

    QJSValue factory = engine.evaluate(QStringLiteral(
        "(function(t){ return {"
        "  setTimeout:    function(fn, ms){ return t.setTimeout(fn, ms|0); },"
        "  setInterval:   function(fn, ms){ return t.setInterval(fn, ms|0); },"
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

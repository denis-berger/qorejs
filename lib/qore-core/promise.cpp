#include "promise.h"
#include "event-tracker.h"

#include <QJSValue>
#include <QQmlEngine>

// -----------------------------------------------------------------------------

TrackerBridge::~TrackerBridge()
{
    while (m_held > 0)
        release();
}

// -----------------------------------------------------------------------------

void TrackerBridge::retain()
{
    ++m_held;
    m_t.retain();
}

// -----------------------------------------------------------------------------

void TrackerBridge::release()
{
    --m_held;
    m_t.release();
}

// -----------------------------------------------------------------------------

void installPromise(QQmlEngine& engine, EventTracker& tracker)
{
    auto* bridge = new TrackerBridge(tracker, &engine);
    QJSValue bridgeJs = engine.newQObject(bridge);

    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(__tracker){
            return function signalToPromise(obj, name) {
                var sig = obj && obj[name];
                if (!sig || typeof sig.connect !== 'function')
                    return Promise.reject(new TypeError(
                        "signalToPromise: no signal '" + name + "'"));
                __tracker.retain();
                var inner = new Promise(function(resolve){
                    var handler = function() {
                        try { sig.disconnect(handler); } catch (_) {}
                        resolve(Array.prototype.slice.call(arguments));
                    };
                    sig.connect(handler);
                });
                // Release in a .then on `inner` (not the caller's promise) so
                // the tracker drops to 0 in the SAME microtask drain as any
                // .then the caller attaches. Qt processes its next event
                // (incl. our deferred auto-quit) only after that drain — so
                // a chained signalToPromise gets to retain again before the
                // quit lambda re-checks the count.
                inner.then(function(){ __tracker.release(); },
                           function(){ __tracker.release(); });
                return inner;
            };
        })
    )JS"));
    if (factory.isError()) {
        qFatal("installPromise: factory eval failed: %s",
               qPrintable(factory.toString()));
    }
    QJSValue fn = factory.call({ bridgeJs });
    engine.globalObject().setProperty(QStringLiteral("signalToPromise"), fn);
}

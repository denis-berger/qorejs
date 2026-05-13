#include "promise.h"

#include "event_tracker.h"

#include <QJSValue>
#include <QQmlEngine>

void TrackerBridge::retain()  { m_t.retain(); }
void TrackerBridge::release() { m_t.release(); }

void installPromise(QQmlEngine& engine, EventTracker& tracker) {
    auto* bridge = new TrackerBridge(tracker, &engine);
    QJSValue bridgeJs = engine.newQObject(bridge);

    QJSValue factory = engine.evaluate(QStringLiteral(R"JS(
        (function(__tracker){
            return function signalToPromise(obj, name) {
                return new Promise(function(resolve, reject){
                    if (!obj || typeof obj[name] !== 'object'
                              || typeof obj[name].connect !== 'function') {
                        reject(new TypeError(
                            "signalToPromise: no signal '" + name + "'"));
                        return;
                    }
                    __tracker.retain();
                    var handler = function() {
                        try { obj[name].disconnect(handler); } catch (_) {}
                        __tracker.release();
                        resolve(Array.prototype.slice.call(arguments));
                    };
                    obj[name].connect(handler);
                });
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

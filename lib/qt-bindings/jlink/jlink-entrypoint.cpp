#include "js-rtt-session.h"

#include <QJSValue>
#include <QQmlEngine>

class EventTracker;

// The door of require("qore:jlink"), found by name (lib/qore-runtime/native-bindings.cpp).
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsRttSession::setTracker(tracker);

    QJSValue ns = engine->newObject();

    ns.setProperty(QStringLiteral("RttSession"),
                   engine->newQMetaObject(&JsRttSession::staticMetaObject));

    return ns;
}

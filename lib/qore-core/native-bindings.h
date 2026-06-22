#pragma once

#include <QHash>
#include <QJSValue>
#include <QString>

class QQmlEngine;
class EventTracker;

// Loader for first-party `Qore.*` binding plugins reached from JS via
// `require('qore:<name>')` (e.g. 'qore:serial', 'qore:network'). Each plugin is
// the same `.so` the QML engine dlopens for `import Qore.<Name>`, but exporting
// an extra C entrypoint:
//
//     extern "C" QJSValue qorejs_register_module(QQmlEngine*, EventTracker*);
//
// which builds and returns a namespace object of Q-prefixed constructors
// (installing NO globals). This struct resolves the plugin under the engine's
// QML import paths, dlopens it, calls the entrypoint, caches the namespace by
// name, and hands it back. A missing plugin/symbol throws at the require site.
class NativeBindings {
public:
    explicit NativeBindings(QQmlEngine& engine, EventTracker* tracker = nullptr)
        : m_engine(engine), m_tracker(tracker) {}

    void setTracker(EventTracker* tracker) { m_tracker = tracker; }

    // request is the full 'qore:<name>' string. Returns the namespace, or
    // Undefined after calling engine.throwError() on failure.
    QJSValue load(const QString& request);

    static bool isNativeScheme(const QString& request) {
        return request.startsWith(QLatin1String("qore:"));
    }

private:
    QQmlEngine&              m_engine;
    EventTracker*            m_tracker = nullptr;
    QHash<QString, QJSValue> m_cache; // short name -> namespace
};

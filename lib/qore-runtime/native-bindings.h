#pragma once

#include <QHash>
#include <QJSValue>
#include <QString>

class QQmlEngine;
class EventTracker;

// Add the host's QML import paths to `engine`: the <exe-dir>/qml dir beside the
// binary (dev/build trees) plus Qt's standard colon-separated $QML_IMPORT_PATH.
// These are the dirs `import Qore.<Name>`/`import Tui` and the `qore:` require
// loader resolve plugins under. Called for both the host engine and each Worker
// engine so workers can `require('qore:<name>')` too.
void addHostImportPaths(QQmlEngine& engine);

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
    // Same signature as a plugin's qorejs_register_module entrypoint.
    using RegisterFn = QJSValue (*)(QQmlEngine*, EventTracker*);

    explicit NativeBindings(QQmlEngine& engine, EventTracker* tracker = nullptr)
        : m_engine(engine), m_tracker(tracker) {}

    void setTracker(EventTracker* tracker) { m_tracker = tracker; }

    // Register a statically linked module under its short name ('network',
    // 'httpserver', ...). Consulted by load() BEFORE the dlopen path, so a
    // host with no dynamic loader (WebAssembly: static-only, no dlopen) can
    // serve `require('qore:<name>')` from code compiled into the binary.
    // Empty table on desktop — zero behavior change.
    static void registerBuiltin(const QString& name, RegisterFn fn);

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

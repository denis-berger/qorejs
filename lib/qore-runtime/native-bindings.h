#pragma once

#include <QHash>
#include <QJSValue>
#include <QString>

class QQmlEngine;
class EventTracker;

// Adds the import paths of the host to an engine: <exe-dir>/qml (a build tree), the modules of an
// install and $QML_IMPORT_PATH. `import` and require('qore:<name>') look there. Every engine needs them,
// that of a Worker too.
void addHostImportPaths(QQmlEngine& engine);

// require('qore:<name>'): loads the plugin of Qore.<Name>, the same .so as `import Qore.<Name>`, and
// calls its
//
//     extern "C" QJSValue qorejs_register_module(QQmlEngine*, EventTracker*);
//
// which returns an object with the constructors and installs NO globals. Kept by name. Throws if the
// plugin or the function is missing.
class NativeBindings {
public:
    // qorejs_register_module().
    using RegisterFn = QJSValue (*)(QQmlEngine*, EventTracker*);

    explicit NativeBindings(QQmlEngine& engine, EventTracker* tracker = nullptr)
        : m_engine(engine), m_tracker(tracker) {}

    void setTracker(EventTracker* tracker) { m_tracker = tracker; }

    // A module that is linked in, by its short name, for a host without dlopen (WebAssembly). load()
    // looks here first. There are none on the desktop.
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

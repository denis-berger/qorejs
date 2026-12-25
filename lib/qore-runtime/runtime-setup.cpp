#include "runtime-setup.h"

#include "esm-loader.h"
#include "event-tracker.h"
#include "exit.h"
#include "import-path.h"
#ifndef Q_OS_WASM
#include "js-process.h"
#endif
#include "promise.h"
#include "native-bindings.h"
#include "require.h"
#include "session.h"
#include "signal-handler.h"
#include "timers.h"
#include "worker.h"
#include "register-all.h"
#include "register-qml-bindings.h"
#include "repl.h"

#include <QDir>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlEngine>
#include <QtQml>

// -----------------------------------------------------------------------------

// The host-portable `Qore` plugin (lib/qore-qml) exposes stateless system
// singletons (Sys/Crypto/Bytes) declaratively, so any QML host can
// `import Qore`. For plain `.js` scripts we alias the SAME singleton instances
// to bare globals — one backing object, two seams (per the host-portability
// rule in plans/done/012-js-additional-bindings.md). Types are resolved off the import
// path, so this must run AFTER addHostImportPaths() below.
static void aliasQoreSingletons(QQmlEngine* engine)
{
    // Loading a throwaway `import Qore` component both triggers plugin
    // registration off the import path (qmlTypeId alone does not) and hands us
    // the singleton instances; the holder is discarded, the engine-owned
    // singletons live on.
    QQmlComponent comp(engine);
    comp.setData(
        "import QtQml\n"
        "import Qore\n"
        "QtObject {\n"
        "  property var sys: Sys\n"
        "  property var crypto: Crypto\n"
        "  property var bytes: Bytes\n"
        "  property var fs: Fs\n"
        "  property var mime: Mime\n"
        "}\n",
        QUrl());
    QObject* holder = comp.isError() ? nullptr : comp.create();
    if (!holder) {
        qWarning("qorejs: could not load Qore module for JS globals: %s",
                 qPrintable(comp.errorString()));
        return;
    }

    auto g = engine->globalObject();
    const std::pair<const char*, const char*> pairs[] = {
        { "Sys", "sys" }, { "Crypto", "crypto" }, { "Bytes", "bytes" },
        { "Fs", "fs" }, { "Mime", "mime" }
    };
    for (const auto& [global, prop] : pairs) {
        if (QObject* obj = holder->property(prop).value<QObject*>())
            g.setProperty(QString::fromLatin1(global), engine->newQObject(obj));
    }
    holder->deleteLater();
}

// The host-portable `Log` plugin (lib/log) exposes the `Log` singleton
// declaratively, so any QML host can `import Log`. For plain `.js` scripts we
// alias the SAME singleton instance to a bare `Log` global — one backing
// object, two seams (same pattern as aliasQoreSingletons above). Constructing
// the singleton here is also what installs LogCore's message handler eagerly
// in qorejs: the handler chains to scriptMessageHandler, so existing scripts
// are byte-identical. Under qoreml (no installRuntimeOn) the handler installs
// lazily on first `import Log`. Runs after addHostImportPaths().
static void aliasLogSingleton(QQmlEngine* engine)
{
    QQmlComponent comp(engine);
    comp.setData(
        "import QtQml\n"
        "import Log\n"
        "QtObject {\n"
        "  property var log: Log\n"
        "}\n",
        QUrl());
    QObject* holder = comp.isError() ? nullptr : comp.create();
    if (!holder) {
        qWarning("qorejs: could not load Log module for JS global: %s",
                 qPrintable(comp.errorString()));
        return;
    }

    if (QObject* obj = holder->property("log").value<QObject*>())
        engine->globalObject().setProperty(QStringLiteral("Log"),
                                           engine->newQObject(obj));
    holder->deleteLater();
}

// -----------------------------------------------------------------------------

Runtime installRuntimeOn(QQmlEngine& engine, EventTracker& tracker,
                         const RuntimeOptions& opts)
{
    auto global = engine.globalObject();

    // Script identity globals (argv / __filename / __dirname). Skipped for
    // embedding hosts that wire an engine without a backing script file.
    QString absDir = QDir::currentPath();
    if (!opts.scriptPath.isEmpty()) {
        // argv: argv[0] is the script path (Node convention; differs from C).
        QJSValue argv = engine.newArray(opts.scriptArgs.size() + 1);
        argv.setProperty(0, opts.scriptPath);
        for (int i = 0; i < opts.scriptArgs.size(); ++i) {
            argv.setProperty(quint32(i + 1), opts.scriptArgs.at(i));
        }
        global.setProperty(QStringLiteral("argv"), argv);

        // __filename / __dirname for the top-level script. `-e` mode uses
        // "<eval>" as the script path; don't join it with cwd — keep the
        // bracketed sentinel intact and report cwd as __dirname directly.
        QString absFile;
        if (opts.scriptPath == QStringLiteral("<eval>")) {
            absFile = opts.scriptPath;
            absDir  = QDir::currentPath();
        } else {
            QFileInfo fi(opts.scriptPath);
            absFile = fi.absoluteFilePath();
            absDir  = fi.absolutePath();
        }
        global.setProperty(QStringLiteral("__filename"), absFile);
        global.setProperty(QStringLiteral("__dirname"),  absDir);
    }

    if (opts.installExitGlobal)
        installExit(engine, tracker);
    installTimers(engine, tracker);
    installPromise(engine, tracker);
    if (opts.installPosixSignals)
        installSignalHandler(engine, tracker);

    auto* requireHost = new RequireHost(engine, &engine);
    requireHost->setTracker(&tracker);
    installRequire(engine, *requireHost, absDir);
    if (const QString suffix = QFileInfo(opts.scriptPath).suffix().toLower();
        suffix != QLatin1String("mjs") && suffix != QLatin1String("qml"))
        requireHost->setMainScript(opts.scriptPath);

    auto* esmLoader = new ModuleLoader(engine, &engine);
    esmLoader->setRequireHost(requireHost);   // quirk #39 guard
    installEsmLoader(engine, *esmLoader);

    registerQtBindings(engine, tracker);
    registerQmlBindings();

    // Worker is a host primitive (worker.cpp lives in qore-runtime, not in
    // qt-bindings), so it is registered here for the main engine — and in
    // worker.cpp for each worker engine — rather than by registerQtBindings.
    JsWorker::s_tracker = &tracker;
    global.setProperty("Worker", engine.newQMetaObject(&JsWorker::staticMetaObject));

    // Session is Worker's same-thread sibling: an isolated engine per
    // connection, sharing this thread's ONE tracker (quirk #22). Registered
    // here — not in register-all.cpp — because only qore-runtime knows
    // installRuntimeOn. A session engine gets `Session` too, so nesting works.
    JsSession::s_tracker = &tracker;
    JsSession::s_max     = opts.maxSessions;
    if (const QByteArray env = qgetenv("QOREJS_MAX_SESSIONS"); !env.isEmpty()) {
        bool ok = false;
        const int n = env.toInt(&ok);
        if (ok && n >= 0)
            JsSession::s_max = n;
    }
    global.setProperty("Session", engine.newQMetaObject(&JsSession::staticMetaObject));

    // The TUI widgets now live in a standalone `Tui` QML plugin (importable by
    // any QML host: `qml`, `qmlscene`, ...). qorejs imports it like everyone
    // else. The default Qt QML import path covers an installed plugin; for
    // dev/build trees, look beside the executable (<build>/qml) and honour
    // Qt's standard colon-separated $QML_IMPORT_PATH (the same var qoreml and
    // the stock `qml` tool use, so module overrides are portable across hosts).
    addHostImportPaths(engine);

    // ... and a JS door onto the same list, for a script that GENERATES a module
    // at runtime (the rung-5 client codegens its `Device` proxies into a temp
    // dir and must add it before loading the document that imports them).
    installAddImportPath(engine);

    // Bare-global aliases for the host-portable Qore singletons (needs the
    // import path set above).
    aliasQoreSingletons(&engine);

    // Bare-global alias for the Log singleton (also installs the dispatch
    // handler eagerly — see aliasLogSingleton).
    aliasLogSingleton(&engine);

    // Shared REPL evaluation core — the seam for interactive front-ends.
    // `qorejs -i` calls Repl directly in C++; a telnet/Tui front-end reaches
    // the same logic via this global. One stateless method, exposed for every
    // mode — and it's the binding the future Tui backend needs anyway.
    global.setProperty(QStringLiteral("repl"),
                       engine.newQObject(new Repl(engine, &engine)));

    return Runtime { &engine, &tracker, requireHost, esmLoader };
}

OwnedRuntime makeRuntime(const QString& scriptPath,
                         const QStringList& scriptArgs)
{
    auto* engine  = new QQmlEngine();
    auto* tracker = new EventTracker();
    return OwnedRuntime(installRuntimeOn(*engine, *tracker, { scriptPath, scriptArgs }));
}

OwnedRuntime::~OwnedRuntime()
{
#ifndef Q_OS_WASM
    JsProcess::leaveRunningOnDelete(true);
#endif
    JsWorker::stopAll(engine);
    delete engine;
    delete tracker;
}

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

// Makes singletons of a QML module globals: a script then has the same instances that a document gets
// with `import`.
static void aliasModule(QQmlEngine& engine, const QByteArray& module,
                        std::initializer_list<const char*> names)
{
    // Only loading a document registers the types of a plugin, qmlTypeId() does not. The document can
    // go, the engine keeps the singletons.
    QByteArray source = "import QtQml\nimport " + module + "\nQtObject {\n";
    for (const char* name : names)
        source += QByteArray("  property var the") + name + ": " + name + "\n";
    source += "}\n";

    QQmlComponent comp(&engine);
    comp.setData(source, QUrl());
    QObject* holder = comp.isError() ? nullptr : comp.create();
    if (!holder) {
        qWarning("qorejs: could not load the module %s for its JS globals: %s",
                 module.constData(), qPrintable(comp.errorString()));
        return;
    }
    for (const char* name : names) {
        if (QObject* obj = holder->property(QByteArray("the") + name).value<QObject*>())
            engine.globalObject().setProperty(QString::fromLatin1(name), engine.newQObject(obj));
    }
    holder->deleteLater();
}

// -----------------------------------------------------------------------------

void aliasSingletons(QQmlEngine& engine)
{
    aliasModule(engine, "Qore", { "Sys", "Crypto", "Bytes", "Fs", "Mime" });
    // This also installs the message handler of the log, in front of the one of the program. In qoreml
    // the first `import Log` does that.
    aliasModule(engine, "Log", { "Log" });
}

// -----------------------------------------------------------------------------

Runtime installRuntimeOn(QQmlEngine& engine, EventTracker& tracker,
                         const RuntimeOptions& opts)
{
    auto global = engine.globalObject();

    // An embedding host may have no script.
    QString absDir = QDir::currentPath();
    if (!opts.scriptPath.isEmpty()) {
        // argv[0] is the script, as in Node.
        QJSValue argv = engine.newArray(opts.scriptArgs.size() + 1);
        argv.setProperty(0, opts.scriptPath);
        for (int i = 0; i < opts.scriptArgs.size(); ++i) {
            argv.setProperty(quint32(i + 1), opts.scriptArgs.at(i));
        }
        global.setProperty(QStringLiteral("argv"), argv);

        // `-e` has "<eval>" as its path: not to be joined with the working directory.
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

    // Here and not in registerQtBindings(), which does not know this library. worker.cpp does the same
    // for the engine of a worker.
    JsWorker::s_tracker = &tracker;
    global.setProperty("Worker", engine.newQMetaObject(&JsWorker::staticMetaObject));

    // An engine of a session has `Session` too, so they may nest.
    JsSession::s_tracker = &tracker;
    JsSession::s_max     = opts.maxSessions;
    if (const QByteArray env = qgetenv("QOREJS_MAX_SESSIONS"); !env.isEmpty()) {
        bool ok = false;
        const int n = env.toInt(&ok);
        if (ok && n >= 0)
            JsSession::s_max = n;
    }
    global.setProperty("Session", engine.newQMetaObject(&JsSession::staticMetaObject));

    addHostImportPaths(engine);

    installAddImportPath(engine);

    aliasSingletons(engine);

    // For the front-ends in JS and QML.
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

#include "engine-setup.h"

#include "esm-loader.h"
#include "event-tracker.h"
#include "exit.h"
#include "promise.h"
#include "require.h"
#include "signal-handler.h"
#include "timers.h"
#include "worker.h"
#include "register-all.h"
#include "register-qml-bindings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJSValue>
#include <QProcessEnvironment>
#include <QQmlEngine>

// -----------------------------------------------------------------------------

Runtime makeRuntime(const QString& scriptPath,
                    const QStringList& scriptArgs)
{
    auto* engine  = new QQmlEngine();
    auto* tracker = new EventTracker(engine);

    // argv: argv[0] is the script path (Node convention; differs from C).
    QJSValue argv = engine->newArray(scriptArgs.size() + 1);
    argv.setProperty(0, scriptPath);
    for (int i = 0; i < scriptArgs.size(); ++i) {
        argv.setProperty(quint32(i + 1), scriptArgs.at(i));
    }

    auto global = engine->globalObject();
    global.setProperty(QStringLiteral("argv"), argv);

    // __filename / __dirname for the top-level script. `-e` mode uses
    // "<eval>" as the script path; don't join it with cwd — keep the
    // bracketed sentinel intact and report cwd as __dirname directly.
    QString absFile, absDir;
    if (scriptPath == QStringLiteral("<eval>")) {
        absFile = scriptPath;
        absDir  = QDir::currentPath();
    } else {
        QFileInfo fi(scriptPath);
        absFile = fi.absoluteFilePath();
        absDir  = fi.absolutePath();
    }
    global.setProperty(QStringLiteral("__filename"), absFile);
    global.setProperty(QStringLiteral("__dirname"),  absDir);

    installExit(*engine, *tracker);
    installTimers(*engine, *tracker);
    installPromise(*engine, *tracker);
    installSignalHandler(*engine, *tracker);

    auto* requireHost = new RequireHost(*engine, engine);
    installRequire(*engine, *requireHost, absDir);

    auto* esmLoader = new ModuleLoader(*engine, engine);
    installEsmLoader(*engine, *esmLoader, absDir);

    registerQtBindings(*engine, *tracker);
    registerQmlBindings();

    // Inject the binding registrar so Worker threads register the same Qt
    // bindings on their own engines (keeps qore-core free of a qt-bindings dep).
    JsWorker::s_registrar = registerQtBindings;

    // The TUI widgets now live in a standalone `Tui` QML plugin (importable by
    // any QML host: `qml`, `qmlscene`, ...). qorejs imports it like everyone
    // else. The default Qt QML import path covers an installed plugin; for
    // dev/build trees, look beside the executable (<build>/qml) and honour
    // Qt's standard colon-separated $QML_IMPORT_PATH (the same var qoreml and
    // the stock `qml` tool use, so module overrides are portable across hosts).
    engine->addImportPath(QCoreApplication::applicationDirPath() +
                          QStringLiteral("/qml"));

    const QString qmlPath =
        QProcessEnvironment::systemEnvironment().value(QStringLiteral("QML_IMPORT_PATH"));
    if (!qmlPath.isEmpty()) {
        const auto paths = qmlPath.split(QLatin1Char(':'), Qt::SkipEmptyParts);
        for (const QString& p : paths)
            engine->addImportPath(p);
    }

    return Runtime { engine, tracker, requireHost, esmLoader };
}

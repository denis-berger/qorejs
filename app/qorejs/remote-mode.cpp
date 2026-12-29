#include "remote-mode.h"
#include "event-tracker.h"
#include "js-call.h"
#include "local-link.h"
#include "memory-files.h"

#include <QByteArray>
#include <QFile>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTextStream>

// -----------------------------------------------------------------------------

int runEmbeddedJsHost(QQmlEngine& engine, const QString& qrcPath)
{
    QFile f(qrcPath);
    if (!f.open(QIODevice::ReadOnly)) {
        QTextStream(stderr) << "qorejs: cannot open embedded host " << qrcPath
                            << ": " << f.errorString() << "\n";
        return 1;
    }
    const QString src = QString::fromUtf8(f.readAll());
    f.close();

    installMemoryFiles(engine);
    installLocalLink(engine);

    // "qrc:" + ":/foo" — the URL form V4 reports in stack traces.
    const JsOutcome outcome = evaluateJs(engine, src, QStringLiteral("qrc") + qrcPath);
    if (outcome.threw) {
        QTextStream(stderr) << "Uncaught " << outcome.describe() << "\n";
        return 1;
    }
    return -1;   // caller does `return app.exec();`
}

// -----------------------------------------------------------------------------

// `mdns:<name>` as the address of a client: mdns-endpoint.js looks it up and then starts the client.
// `mode`: the kind of host, "screen" or "state".
static bool runMdnsEndpoint(QQmlEngine& engine, const QString& mode, int* rc)
{
    if (!engine.globalObject().property(QStringLiteral("argv")).property(1)
             .toString().startsWith(QLatin1String("mdns:")))
        return false;
    engine.globalObject().setProperty(QStringLiteral("__qoreMdnsMode"), mode);
    *rc = runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/mdns-endpoint.js"));
    return true;
}

// -----------------------------------------------------------------------------

int runServe(QQmlEngine& engine, EventTracker& tracker)
{
    // Nothing keeps the event loop alive before the first client comes (quirk #5).
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/serve-host.js"));
}

// -----------------------------------------------------------------------------

int runRemoteUi(QQmlEngine& engine, EventTracker& tracker)
{
    // Ends by Qt.exit().
    tracker.disableAutoQuit();
    int rc = 0;
    if (runMdnsEndpoint(engine, QStringLiteral("screen"), &rc))
        return rc;

    QQmlComponent comp(&engine,
                       QUrl(QStringLiteral("qrc:/qorejs/remote-client.qml")));
    if (comp.isError()) {
        QTextStream(stderr) << "qorejs: remote-ui load error:\n"
                            << comp.errorString();
        return 1;
    }
    QObject* root = comp.create();
    if (!root) {
        QTextStream(stderr) << "qorejs: remote-ui failed to instantiate\n";
        return 1;
    }
    root->setParent(&engine);   // live across app.exec()
    return -1;
}

// -----------------------------------------------------------------------------

int runServeState(QQmlEngine& engine, EventTracker& tracker)
{
    // As in runServe().
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine,
                             QStringLiteral(":/qorejs/serve-state-host.js"));
}

// -----------------------------------------------------------------------------

int runRemoteState(QQmlEngine& engine, EventTracker& tracker)
{
    // Ends by Qt.exit(): a lost link freezes the UI (plans/009-tui-remote.md §10.8).
    tracker.disableAutoQuit();
    int rc = 0;
    if (runMdnsEndpoint(engine, QStringLiteral("state"), &rc))
        return rc;
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/remote-state-host.js"));
}

// -----------------------------------------------------------------------------

int runDiscover(QQmlEngine& engine, EventTracker& tracker)
{
    // Waiting for D-Bus signals keeps nothing alive. The script ends by a timer of its own.
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/discover-host.js"));
}

// -----------------------------------------------------------------------------

int runServeWeb(QQmlEngine& engine, EventTracker& tracker)
{
    // As in runServe().
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/serve-web-host.js"));
}

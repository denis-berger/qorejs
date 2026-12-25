#include "remote-mode.h"
#include "event-tracker.h"

#include <QByteArray>
#include <QFile>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTextStream>

// -----------------------------------------------------------------------------

// Evaluate an embedded (qrc) JS host on the shared engine. Three of the four
// remote modes are "a JS script the binary carries", differing only in resource
// path and argv contract. Returns the runner convention: 1 on failure, -1 for
// "enter the event loop".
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

    // "qrc:" + ":/foo" — the URL form V4 reports in stack traces.
    QJSValue result = engine.evaluate(src, QStringLiteral("qrc") + qrcPath);
    if (result.isError()) {
        QTextStream(stderr)
            << "Uncaught " << result.property("name").toString() << ": "
            << result.property("message").toString() << "\n"
            << result.property("stack").toString() << "\n";
        return 1;
    }
    return -1;   // caller does `return app.exec();`
}

// -----------------------------------------------------------------------------

// The client modes accept `mdns:<name>` for their address token. Resolving it
// is asynchronous, so qrc mdns-endpoint.js runs INSTEAD of the client: it
// resolves, rewrites argv[1] and then starts the client itself. `mode` is the
// host kind the client needs ("screen" | "state"), handed over as a global.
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
    // A listening server is a long-lived actor (Web-Worker-like): its top level
    // finishes with no async refcount held before the first client, so the 5 ms
    // auto-quit (quirk #5) must not fire. The QTcpServer wrapper also retains
    // the tracker while listening; disabling here is belt-and-suspenders and
    // matches the REPL's long-lived contract.
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/serve-host.js"));
}

// -----------------------------------------------------------------------------

int runRemoteUi(QQmlEngine& engine, EventTracker& tracker)
{
    // The LocalTerminal owns stdin in raw mode and quits via Qt.exit()/socket
    // disconnect, not the tracker — same lifetime contract as runReplTui.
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
    // Same long-lived-actor contract as runServe: the HttpServer holds no
    // tracker refcount before the first client connects.
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine,
                             QStringLiteral(":/qorejs/serve-state-host.js"));
}

// -----------------------------------------------------------------------------

int runRemoteState(QQmlEngine& engine, EventTracker& tracker)
{
    // The app document owns the lifetime and quits via Qt.exit(); a dropped
    // link must FREEZE the UI (009-tui-remote.md §10.8), not end the process. This
    // replaces the 1-hour keep-alive setInterval the example host carried.
    tracker.disableAutoQuit();
    int rc = 0;
    if (runMdnsEndpoint(engine, QStringLiteral("state"), &rc))
        return rc;
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/remote-state-host.js"));
}

// -----------------------------------------------------------------------------

int runDiscover(QQmlEngine& engine, EventTracker& tracker)
{
    // D-Bus signal subscriptions hold no tracker refcount: the browse window
    // would be cut by the auto-quit. The host exits on its own timer.
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/discover-host.js"));
}

// -----------------------------------------------------------------------------

int runServeWeb(QQmlEngine& engine, EventTracker& tracker)
{
    // Same long-lived-actor contract as the other serving modes.
    tracker.disableAutoQuit();
    return runEmbeddedJsHost(engine, QStringLiteral(":/qorejs/serve-web-host.js"));
}

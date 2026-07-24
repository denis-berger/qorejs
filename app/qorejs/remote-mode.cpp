#include "remote-mode.h"
#include "event-tracker.h"

#include <QByteArray>
#include <QFile>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTextStream>

// -----------------------------------------------------------------------------

int runServe(QQmlEngine& engine, EventTracker& tracker)
{
    // A listening server is a long-lived actor (Web-Worker-like): its top level
    // finishes with no async refcount held before the first client, so the 5 ms
    // auto-quit (quirk #5) must not fire. The QTcpServer wrapper also retains
    // the tracker while listening; disabling here is belt-and-suspenders and
    // matches the REPL's long-lived contract.
    tracker.disableAutoQuit();

    QFile f(QStringLiteral(":/qorejs/serve-host.js"));
    if (!f.open(QIODevice::ReadOnly)) {
        QTextStream(stderr) << "qorejs: cannot open embedded serve host: "
                            << f.errorString() << "\n";
        return 1;
    }
    const QString src = QString::fromUtf8(f.readAll());
    f.close();

    QJSValue result =
        engine.evaluate(src, QStringLiteral("qrc:/qorejs/serve-host.js"));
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

int runRemoteUi(QQmlEngine& engine, EventTracker& tracker)
{
    // The LocalTerminal owns stdin in raw mode and quits via Qt.exit()/socket
    // disconnect, not the tracker — same lifetime contract as runReplTui.
    tracker.disableAutoQuit();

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

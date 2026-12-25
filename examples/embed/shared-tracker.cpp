// shared-tracker — embedding demo: several QQmlEngines on ONE main thread, all
// sharing a single EventTracker, all able to call the same host QObject.
//
// This is the supported shape for embedding qorejs into an existing Qt app
// (a REPL engine beside the app's own engine, etc.). The key rule: the
// EventTracker is a per-thread resource, so the host constructs exactly one and
// passes it to every engine via installRuntimeOn(). See plans/done/005-interactive-hosting.md.
//
// Build: enabled by default (QOREJS_BUILD_EXAMPLES=ON) → build/qore-embed-demo.
// Run from the build dir so the Qore/Tui QML plugins resolve.

#include "runtime-setup.h"
#include "event-tracker.h"

#include <QCoreApplication>
#include <QQmlEngine>
#include <QTimer>
#include <QDebug>

// A live object the host already owns — the kind of thing an embedder exposes
// to scripts. Callable members must be Q_INVOKABLE/slots (V4 quirk #16).
class Bus : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE void ping(const QString& who) {
        qInfo().noquote() << "[bus] ping from" << who;
    }
};

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // ONE tracker for the whole main thread, owned by the host. The host owns
    // the loop, so disable auto-quit — scripts finishing must not kill us.
    EventTracker tracker;
    tracker.setQuitFn([] {});

    // A host-owned QObject. CppOwnership so no engine's GC ever deletes it
    // (essential when several engines wrap the same object).
    Bus bus;
    QQmlEngine::setObjectOwnership(&bus, QQmlEngine::CppOwnership);

    // Two independent engines on the SAME thread, sharing the one tracker.
    // Each has its own global namespace; installExitGlobal=false keeps the
    // qorejs exit() out of the embed (it would kill the host loop).
    QQmlEngine engineA, engineB;
    RuntimeOptions opts;
    opts.installExitGlobal   = false;
    opts.installPosixSignals = false;
    installRuntimeOn(engineA, tracker, opts);
    installRuntimeOn(engineB, tracker, opts);

    // Expose the SAME C++ object to both engines (quirk #9: globalObject()).
    for (QQmlEngine* e : { &engineA, &engineB })
        e->globalObject().setProperty("bus", e->newQObject(&bus));

    // Each engine schedules async work; both retain the SAME tracker.
    engineA.evaluate("bus.ping('engine A'); setTimeout(function(){ bus.ping('A timer'); }, 50);");
    engineB.evaluate("bus.ping('engine B'); setTimeout(function(){ bus.ping('B timer'); }, 80);");

    qInfo().noquote() << "pending async ops on shared tracker:" << tracker.count();

    // Stop the demo once both timers have fired; the count must be back to zero.
    QTimer::singleShot(200, &app, [&] {
        qInfo().noquote() << "remaining after timers:" << tracker.count();
        app.quit();
    });

    return app.exec();
}

#include "shared-tracker.moc"

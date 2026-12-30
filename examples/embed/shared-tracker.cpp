// Several engines on one thread with one EventTracker, and a QObject of the host in all of them:
// how to embed qorejs in a program that is there already (docs/qorejs/11-embedding.md).
//
// The tracker belongs to the thread: the host makes one and gives it to every engine.
// Runs from the build folder: build/qore-embed-demo.

#include "runtime-setup.h"
#include "event-tracker.h"

#include <QCoreApplication>
#include <QQmlEngine>
#include <QTimer>
#include <QDebug>

// What scripts call has to be Q_INVOKABLE or a slot.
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

    // The host has the loop: scripts that end must not end it.
    EventTracker tracker;
    tracker.setQuitFn([] {});

    // CppOwnership: no engine may delete it.
    Bus bus;
    QQmlEngine::setObjectOwnership(&bus, QQmlEngine::CppOwnership);

    // Each has its own globals, and no exit(), which would end the host.
    QQmlEngine engineA, engineB;
    RuntimeOptions opts;
    opts.installExitGlobal   = false;
    opts.installPosixSignals = false;
    installRuntimeOn(engineA, tracker, opts);
    installRuntimeOn(engineB, tracker, opts);

    for (QQmlEngine* e : { &engineA, &engineB })
        e->globalObject().setProperty("bus", e->newQObject(&bus));

    engineA.evaluate("bus.ping('engine A'); setTimeout(function(){ bus.ping('A timer'); }, 50);");
    engineB.evaluate("bus.ping('engine B'); setTimeout(function(){ bus.ping('B timer'); }, 80);");

    qInfo().noquote() << "pending async ops on shared tracker:" << tracker.count();

    // Both timers have fired: nothing is pending.
    QTimer::singleShot(200, &app, [&] {
        qInfo().noquote() << "remaining after timers:" << tracker.count();
        app.quit();
    });

    return app.exec();
}

#include "shared-tracker.moc"

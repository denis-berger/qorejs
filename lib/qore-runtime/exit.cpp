#include "exit.h"
#include "event-tracker.h"

#include <QCoreApplication>
#include <QJSValue>
#include <QQmlEngine>
#include <QTimer>

// -----------------------------------------------------------------------------

void ExitHelper::exit(int code)
{
    // The first call wins: a stray exit(0) must not undo an exit(1).
    if (m_exitRequested)
        return;
    m_exitRequested = true;

    // A racing auto-quit would end the program with 0.
    if (m_tracker)
        m_tracker->disableAutoQuit();
    // Queued: QCoreApplication::exit() does nothing before exec(), in Component.onCompleted for one.
    QTimer::singleShot(0, qApp, [code]{ QCoreApplication::exit(code); });
}

// -----------------------------------------------------------------------------

void installExit(QQmlEngine& engine, EventTracker& tracker)
{
    auto* helper = new ExitHelper(&tracker, &engine);
    QJSValue helperJs = engine.newQObject(helper);
    auto global = engine.globalObject();

    // Qt.quit() and Qt.exit(code) go the same way. They work under qoreml too.
    QObject::connect(&engine, &QQmlEngine::quit, helper,
                     [helper] { helper->exit(0); });
    QObject::connect(&engine, &QQmlEngine::exit, helper,
                     [helper](int code) { helper->exit(code); });

    // Only a number: exit("done") must not end with 0.
    QJSValue bound = engine.evaluate(QStringLiteral(
        "(function(h){ return function exit(c){"
        "  if (c === undefined) c = 0;"
        "  if (typeof c !== 'number' || !isFinite(c))"
        "    throw new TypeError('exit: code must be a finite number, got ' + typeof c);"
        "  h.exit(c|0);"
        "}; })"
    )).call({ helperJs });
    global.setProperty(QStringLiteral("exit"), bound);
}

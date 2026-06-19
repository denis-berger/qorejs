#include "exit.h"
#include "event-tracker.h"

#include <QCoreApplication>
#include <QJSValue>
#include <QQmlEngine>
#include <QTimer>

// -----------------------------------------------------------------------------

void ExitHelper::exit(int code)
{
    // First call wins. Otherwise a later exit(0) from a stray async chain
    // could downgrade an earlier exit(1) — Qt's QCoreApplication::exit()
    // honors the most recent call within an iteration.
    if (m_exitRequested)
        return;
    m_exitRequested = true;

    // Inhibit auto-quit so a racing maybeQuit() can't clobber our exit code
    // with QCoreApplication::quit() (which is exit(0)).
    if (m_tracker)
        m_tracker->disableAutoQuit();
    // Queue the actual exit so it runs once the event loop is active.
    // Calling QCoreApplication::exit() before app.exec() (e.g. from a QML
    // Component.onCompleted handler during component.create()) is a no-op.
    QTimer::singleShot(0, qApp, [code]{ QCoreApplication::exit(code); });
}

// -----------------------------------------------------------------------------

void installExit(QQmlEngine& engine, EventTracker& tracker)
{
    auto* helper = new ExitHelper(&tracker, &engine);
    QJSValue helperJs = engine.newQObject(helper);
    auto global = engine.globalObject();

    // Route Qt.quit() / Qt.exit(code) through the same sticky-exit path. The
    // stock `qml` tool wires these to the loop; doing so here makes them the
    // portable quit idiom that works under qorejs AND the bare `qoreml` host
    // (so a TUI .qml using Qt.quit() runs unchanged on either).
    QObject::connect(&engine, &QQmlEngine::quit, helper,
                     [helper] { helper->exit(0); });
    QObject::connect(&engine, &QQmlEngine::exit, helper,
                     [helper](int code) { helper->exit(code); });

    // exit(code) — bound to the helper so `this` is correct. Reject
    // non-number codes loudly so `exit("done")` doesn't silently exit 0.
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

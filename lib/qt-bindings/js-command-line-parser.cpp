#include "js-command-line-parser.h"
#include "js-command-line-option.h"
#include "event-tracker.h"
#include "hard-exit.h"   // qore-core shared sentinel
#include "js-args.h"

#include <QCoreApplication>
#include <QTimer>
#include <QTextStream>

thread_local EventTracker* JsCommandLineParser::s_tracker = nullptr;

// Abort the script synchronously with `code` by throwing a hard-exit sentinel
// (lib/qore-core/hard-exit.h). Unlike the deferred exit() global — a request
// queued for the next loop iteration (quirk #7), which let the script body run
// after process() --help/--version — this unwinds the rest of the current
// engine.evaluate() at once. exitCodeOf() (lib/qore-runtime/runner.cpp)
// recognizes the sentinel and returns `code` silently; main() returns it
// WITHOUT entering the event loop. See plans/done/015-hard-exit.md.
//
// throwError() from a Q_INVOKABLE sets a pending exception: control returns
// here normally, but the JS frame for the call throws, aborting everything
// after the process()/showHelp() call site.
//
// In a timer, a signal handler or a promise the throw ends that callback only, and
// in QML just the handler: the exit is asked for as well. Not where auto-quit is off:
// a REPL goes on, and after exit() the first code counts.
//
// Fallback (no JS engine attached — a bare embed without the runtime): a
// deferred QCoreApplication::exit, the old non-terminal behavior.
void JsCommandLineParser::hardExit(int code)
{
    QQmlEngine* engine = engineOf(this);
    if (!engine) {
        QTimer::singleShot(0, qApp, [code] { QCoreApplication::exit(code); });
        return;
    }
    if (s_tracker && !s_tracker->autoQuitDisabled()) {
        const QJSValue exit = engine->globalObject().property(QStringLiteral("exit"));
        if (exit.isCallable()) {
            exit.call({ code });
            // Qt would report the throw out of a signal handler as an error.
            engine->setOutputWarningsToStandardError(false);
        }
    }
    engine->throwError(QJSValue::GenericError, qorejs::hardExitMessage(code));
}

// -----------------------------------------------------------------------------

bool JsCommandLineParser::addOption(QObject* opt)
{
    auto* o = qobject_cast<JsCommandLineOption*>(opt);
    if (!o)
        return false;
    return m_p.addOption(o->opt());
}

// -----------------------------------------------------------------------------

bool JsCommandLineParser::process(const QStringList& arguments)
{
    if (!m_p.parse(arguments)) {
        QTextStream(stderr) << m_p.errorText() << "\n\n" << m_p.helpText();
        hardExit(1);
        return true;
    }
    // Only consult isSet() for options the script actually registered —
    // QCommandLineParser::isSet() qWarning's "option not defined" for an
    // unknown name, which would spam stderr on every process() call.
    if (m_hasHelp && m_p.isSet(QStringLiteral("help"))) {
        QTextStream(stdout) << m_p.helpText();
        hardExit(0);
        return true;
    }
    if (m_hasVersion && m_p.isSet(QStringLiteral("version"))) {
        QTextStream(stdout) << QCoreApplication::applicationVersion() << "\n";
        hardExit(0);
        return true;
    }
    return false;
}

bool JsCommandLineParser::process()
{
    // Of the application's arguments the first is qorejs itself, not the script.
    const QQmlEngine* engine = engineOf(this);
    const QJSValue argv = engine ? engine->globalObject().property(QStringLiteral("argv"))
                                 : QJSValue();
    return process(argv.isArray() ? argv.toVariant().toStringList()
                                  : QCoreApplication::arguments());
}

// -----------------------------------------------------------------------------

void JsCommandLineParser::showHelp()
{
    QTextStream(stdout) << m_p.helpText();
    hardExit(0);
}

void JsCommandLineParser::showVersion()
{
    QTextStream(stdout) << QCoreApplication::applicationVersion() << "\n";
    hardExit(0);
}

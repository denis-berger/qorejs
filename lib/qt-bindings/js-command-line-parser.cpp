#include "js-command-line-parser.h"
#include "js-command-line-option.h"
#include "event-tracker.h"
#include "hard-exit.h"   // qore-core shared sentinel
#include "js-args.h"

#include <QCoreApplication>
#include <QTimer>
#include <QTextStream>

thread_local EventTracker* JsCommandLineParser::s_tracker = nullptr;

// Ends the script at once, by throwing what runner.cpp knows as an exit with `code`
// (lib/qore-core/hard-exit.h, plans/done/015-hard-exit.md). After exit() the rest of the script
// would still run.
//
// In a timer, a signal handler or a promise the throw ends that callback only, and
// in QML just the handler: the exit is asked for as well. Not where auto-quit is off:
// a REPL goes on, and after exit() the first code counts.
//
// Without an engine it is a deferred exit of the application.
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
    // isSet() warns about an option that was not added.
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

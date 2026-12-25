#include "js-command-line-parser.h"
#include "js-command-line-option.h"
#include "hard-exit.h"   // qore-core shared sentinel

#include <QCoreApplication>
#include <QJSEngine>
#include <QJSValue>
#include <QTimer>
#include <QTextStream>

// Abort the script synchronously with `code` by throwing a hard-exit sentinel
// (lib/qore-core/hard-exit.h). Unlike the deferred exit() global — a request
// queued for the next loop iteration (quirk #7), which let the script body run
// after process() --help/--version — this unwinds the rest of the current
// engine.evaluate() at once. reportIfError() (lib/qore-runtime/runner.cpp)
// recognizes the sentinel and returns `code` silently; main() returns it
// WITHOUT entering the event loop. See plans/done/015-hard-exit.md.
//
// throwError() from a Q_INVOKABLE sets a pending exception: control returns
// here normally, but the JS frame for the call throws, aborting everything
// after the process()/showHelp() call site.
//
// Fallback (no JS engine attached — a bare embed without the runtime): a
// deferred QCoreApplication::exit, the old non-terminal behavior.
static void hardExit(QObject* self, int code)
{
    if (auto* eng = qjsEngine(self)) {
        eng->throwError(QJSValue::GenericError, qorejs::hardExitMessage(code));
        return;
    }
    QTimer::singleShot(0, qApp, [code] { QCoreApplication::exit(code); });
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
        hardExit(this, 1);
        return true;
    }
    // Only consult isSet() for options the script actually registered —
    // QCommandLineParser::isSet() qWarning's "option not defined" for an
    // unknown name, which would spam stderr on every process() call.
    if (m_hasHelp && m_p.isSet(QStringLiteral("help"))) {
        QTextStream(stdout) << m_p.helpText();
        hardExit(this, 0);
        return true;
    }
    if (m_hasVersion && m_p.isSet(QStringLiteral("version"))) {
        QTextStream(stdout) << QCoreApplication::applicationVersion() << "\n";
        hardExit(this, 0);
        return true;
    }
    return false;
}

bool JsCommandLineParser::process()
{
    return process(QCoreApplication::arguments());
}

// -----------------------------------------------------------------------------

void JsCommandLineParser::showHelp()
{
    QTextStream(stdout) << m_p.helpText();
    hardExit(this, 0);
}

void JsCommandLineParser::showVersion()
{
    QTextStream(stdout) << QCoreApplication::applicationVersion() << "\n";
    hardExit(this, 0);
}

#include "js-command-line-parser.h"
#include "js-command-line-option.h"

#include <QCoreApplication>
#include <QJSEngine>
#include <QTimer>
#include <QTextStream>

// Request program exit with `code`. We prefer the host's JS `exit(code)` global
// when present (qorejs / any embed that wired installRuntimeOn): it is
// first-call-wins sticky (lib/qore-core/exit.cpp), so a script's own trailing
// exit(0) can NOT override the help(0)/error(1) code process() decided. Like
// every qorejs exit it is deferred (queued for the next loop iteration) so it
// works even when process() runs before app.exec() (quirk #7) — and, also like
// exit(), code after process() still runs to the end of the current eval before
// the loop spins down. (That deferred-exit property is qorejs-wide, not parser-
// specific — call process() before any side effects.)
//
// Fallback (no exit global): a direct deferred QCoreApplication::exit. There's
// no sticky gate then, but no exit global means the script can't race us with
// one either.
static void requestExit(QObject* self, int code)
{
    if (auto* eng = qjsEngine(self)) {
        QJSValue exitFn = eng->globalObject().property(QStringLiteral("exit"));
        if (exitFn.isCallable()) {
            exitFn.call({ QJSValue(code) });
            return;
        }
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
        requestExit(this, 1);
        return true;
    }
    // Only consult isSet() for options the script actually registered —
    // QCommandLineParser::isSet() qWarning's "option not defined" for an
    // unknown name, which would spam stderr on every process() call.
    if (m_hasHelp && m_p.isSet(QStringLiteral("help"))) {
        QTextStream(stdout) << m_p.helpText();
        requestExit(this, 0);
        return true;
    }
    if (m_hasVersion && m_p.isSet(QStringLiteral("version"))) {
        QTextStream(stdout) << QCoreApplication::applicationVersion() << "\n";
        requestExit(this, 0);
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
    requestExit(this, 0);
}

void JsCommandLineParser::showVersion()
{
    QTextStream(stdout) << QCoreApplication::applicationVersion() << "\n";
    requestExit(this, 0);
}

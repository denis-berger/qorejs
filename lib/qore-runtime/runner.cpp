#include "runner.h"
#include "event-tracker.h"
#include "hard-exit.h"
#include "js-call.h"

#include <QFile>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlEngine>
#include <QTextStream>

// -----------------------------------------------------------------------------

void maskShebang(QByteArray& source)
{
    if (source.startsWith("#!"))
        source.replace(0, 2, "//");
}

// -----------------------------------------------------------------------------

int exitCodeOf(const JsOutcome& outcome)
{
    if (!outcome.threw)
        return -1;

    // Hard-exit sentinel (QCommandLineParser::process() --help/--version/error):
    // the throw already aborted the script body synchronously; return the
    // carried code silently so main() exits with it without entering the event
    // loop (no "Uncaught ..." noise). See plans/done/015-hard-exit.md.
    if (outcome.value.isError()) {
        const int code = qorejs::hardExitCode(
            outcome.value.property(QStringLiteral("message")).toString());
        if (code >= 0)
            return code;
    }

    QTextStream(stderr) << "Uncaught " << outcome.describe() << "\n";
    return 1;
}

// -----------------------------------------------------------------------------

int runJsFile(QQmlEngine& engine, EventTracker& tracker,
              const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream(stderr) << "qorejs: cannot open " << path << ": "
                            << f.errorString() << "\n";
        return 1;
    }
    QByteArray src = f.readAll();
    f.close();
    maskShebang(src);

    const JsOutcome outcome = evaluateJs(engine, QString::fromUtf8(src),
                                         QFileInfo(path).absoluteFilePath());
    tracker.topLevelFinished();
    return exitCodeOf(outcome);
}

// -----------------------------------------------------------------------------

int runJsEval(QQmlEngine& engine, EventTracker& tracker,
              const QString& source)
{
    const JsOutcome outcome = evaluateJs(engine, source, QStringLiteral("<eval>"));
    tracker.topLevelFinished();
    return exitCodeOf(outcome);
}

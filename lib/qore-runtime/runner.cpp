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

    // --help and the like: ends without a word, and main() does not start the event loop
    // (lib/qore-core/hard-exit.h).
    const int code = qorejs::hardExitCode(outcome.value);
    if (code >= 0)
        return code;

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

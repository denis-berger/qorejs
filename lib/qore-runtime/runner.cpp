#include "runner.h"
#include "event-tracker.h"
#include "hard-exit.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QJSValue>
#include <QQmlEngine>
#include <QTextStream>

// -----------------------------------------------------------------------------

static QString readScript(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream(stderr) << "qorejs: cannot open " << path << ": "
                            << f.errorString() << "\n";
        return {};
    }
    QByteArray src = f.readAll();
    f.close();

    // Strip shebang line if present.
    if (src.startsWith("#!")) {
        int nl = src.indexOf('\n');
        if (nl >= 0) {
            // Preserve line count for stack traces.
            src.replace(0, nl, QByteArray("//"));
        }
    }
    return QString::fromUtf8(src);
}

// -----------------------------------------------------------------------------

static int reportIfError(const QJSValue& result)
{
    if (!result.isError())
        return -1;

    // Hard-exit sentinel (QCommandLineParser::process() --help/--version/error):
    // the throw already aborted the script body synchronously; return the
    // carried code silently so main() exits with it without entering the event
    // loop (no "Uncaught ..." noise). See plans/done/015-hard-exit.md.
    if (int code = qorejs::hardExitCode(result.property("message").toString());
        code >= 0)
        return code;

    QTextStream(stderr)
        << "Uncaught " << result.property("name").toString() << ": "
        << result.property("message").toString() << "\n"
        << result.property("stack").toString() << "\n";
    return 1;
}

// -----------------------------------------------------------------------------

int runJsFile(QQmlEngine& engine, EventTracker& tracker,
              const QString& path)
{
    QString src = readScript(path);
    if (src.isNull())
        return 1;

    QString absPath = QFileInfo(path).absoluteFilePath();
    QJSValue result = engine.evaluate(src, absPath);
    tracker.topLevelFinished();
    return reportIfError(result);
}

// -----------------------------------------------------------------------------

int runJsEval(QQmlEngine& engine, EventTracker& tracker,
              const QString& source)
{
    QJSValue result = engine.evaluate(source, QStringLiteral("<eval>"));
    tracker.topLevelFinished();
    return reportIfError(result);
}

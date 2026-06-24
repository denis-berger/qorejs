#include "runtime-setup.h"
#include "esm-loader.h"
#include "event-tracker.h"
#include "qml-runner.h"
#include "repl-mode.h"
#include "runner.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <cstdio>
#include <unistd.h>

// -----------------------------------------------------------------------------

// Single source of truth: PROJECT_VERSION from CMakeLists, injected via
// QOREJS_VERSION. Bump the version in CMakeLists.txt only.
constexpr const char* kVersion = "qorejs " QOREJS_VERSION;

// -----------------------------------------------------------------------------

// Route console.log / console.info / console.debug to stdout, console.warn
// / console.error and Qt's internal warnings to stderr. Without this, all
// of Qt's qDebug() output (including console.log) goes to stderr — wrong
// for a scripting interpreter where stdout is the script's primary output.
static void scriptMessageHandler(QtMsgType type, const QMessageLogContext&,
                                 const QString& msg)
{
    FILE* out = (type == QtDebugMsg || type == QtInfoMsg) ? stdout : stderr;
    fputs(qPrintable(msg), out);
    fputc('\n', out);
    fflush(out);
}

// -----------------------------------------------------------------------------

static void printHelp()
{
    QTextStream out(stdout);
    out << "Usage:\n"
        << "  qorejs <script.js> [args...]   Run a JavaScript file\n"
        << "  qorejs <script.qml> [args...]  Run a QML file\n"
        << "  qorejs <script.mjs> [args...]  Run an ES module file\n"
        << "  qorejs -e '<code>'             Evaluate one-liner (JS)\n"
        << "  qorejs -i, --interactive       Interactive REPL (Tui editing +\n"
        << "                                 history on a TTY; line-mode if piped)\n"
        << "  qorejs --version\n"
        << "  qorejs --help\n";
}

// -----------------------------------------------------------------------------

int main(int argc, char** argv)
{
    // Plain console output — strip QtQml's default "qml: " / category prefix
    // and route info/debug to stdout, warn/error to stderr.
    qSetMessagePattern(QStringLiteral("%{message}"));
    qInstallMessageHandler(scriptMessageHandler);

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("qorejs");
    QCoreApplication::setApplicationVersion(QOREJS_VERSION);

    QStringList args = app.arguments();
    args.removeFirst(); // argv[0] = qorejs binary

    if (args.isEmpty()) {
        printHelp();
        return 1;
    }

    const QString& first = args.first();

    if (first == "--help" || first == "-h") {
        printHelp();
        return 0;
    }

    if (first == "--version" || first == "-v") {
        QTextStream(stdout) << kVersion << "\n";
        return 0;
    }

    if (first == "-i" || first == "--interactive") {
        Runtime rt = makeRuntime(QStringLiteral("<repl>"), args.mid(1));
        // On an interactive terminal use the rich Tui front-end (line editing,
        // history, multi-line); when input or output is redirected (pipes,
        // tests) fall back to the cooked-mode line reader. Both drive the same
        // shared `repl` core.
        const bool interactiveTty =
            ::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO);
        int immediate = interactiveTty ? runReplTui(*rt.engine, *rt.tracker)
                                       : runRepl(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "-e") {
        if (args.size() < 2) {
            QTextStream(stderr) << "qorejs: -e requires an argument\n";
            return 1;
        }
        QString source = args.at(1);
        QStringList scriptArgs = args.mid(2);

        Runtime rt = makeRuntime(QStringLiteral("<eval>"), scriptArgs);
        int immediate = runJsEval(*rt.engine, *rt.tracker, source);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    QString path = first;
    QStringList scriptArgs = args.mid(1);

    Runtime rt = makeRuntime(path, scriptArgs);

    QString suffix = QFileInfo(path).suffix().toLower();
    int immediate;
    if (suffix == "qml")
        immediate = runQmlFile(*rt.engine, *rt.tracker, path);
    else if (suffix == "mjs")
        immediate = runEsmFile(*rt.engine, *rt.tracker, path);
    else
        immediate = runJsFile(*rt.engine, *rt.tracker, path);

    if (immediate >= 0)
        return immediate;
    return app.exec();
}

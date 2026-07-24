#include "runtime-setup.h"
#include "esm-loader.h"
#include "event-tracker.h"
#include "qml-runner.h"
#include "remote-mode.h"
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
        << "  qorejs --serve <app.qml> [host:port]\n"
        << "                                 Serve a Screen-rooted .qml over TCP\n"
        << "                                 (default 0.0.0.0:4242)\n"
        << "  qorejs --remote-ui <host:port> Render a remote --serve Screen locally\n"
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

    if (first == "--serve") {
        // args: --serve <app.qml> [host:port]
        if (args.size() < 2) {
            QTextStream(stderr)
                << "qorejs: --serve requires a .qml path\n";
            return 1;
        }
        // argv[1] = app.qml, argv[2] = host:port (serve-host.js reads both).
        Runtime rt = makeRuntime(QStringLiteral("<serve>"), args.mid(1));
        int immediate = runServe(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--remote-ui") {
        // args: --remote-ui <host:port>
        if (args.size() < 2) {
            QTextStream(stderr)
                << "qorejs: --remote-ui requires a host:port\n";
            return 1;
        }
        // Split host:port into two argv entries the client .qml reads as
        // argv[1] = host, argv[2] = port.
        const QString hp = args.at(1);
        const int colon = hp.lastIndexOf(':');
        if (colon < 0) {
            QTextStream(stderr)
                << "qorejs: --remote-ui expects host:port (got '"
                << hp << "')\n";
            return 1;
        }
        QStringList hostPort{hp.left(colon), hp.mid(colon + 1)};
        Runtime rt = makeRuntime(QStringLiteral("<remote-ui>"), hostPort);
        int immediate = runRemoteUi(*rt.engine, *rt.tracker);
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

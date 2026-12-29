#include "runtime-setup.h"
#include "esm-loader.h"
#include "event-tracker.h"
#include "qml-runner.h"
#include "remote-mode.h"
#include "repl-mode.h"
#include "runner.h"
#include "wasm-mode.h"
#include "worker.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QTextStream>
#include <cstdio>
#include <cstdlib>
#ifndef Q_OS_WASM
#include <unistd.h>
#endif

// -----------------------------------------------------------------------------

// The version is set in CMakeLists.txt only.
constexpr const char* kVersion = "qorejs " QOREJS_VERSION;

// -----------------------------------------------------------------------------

// console.log is the output of a script and goes to stdout. Qt would write everything to stderr.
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
        << "                                 Serve a Screen-rooted .qml over a\n"
        << "                                 WebSocket (tcp://: a plain socket)\n"
        << "                                 (default 0.0.0.0:4242)\n"
        << "  qorejs --remote-ui <host:port> Render a remote --serve Screen locally\n"
        << "  qorejs --serve-state <device.qml> [host:port] [--web-root <dir>] [--ble[=hciN]]\n"
        << "                    [--ble-phy=1m|2m|coded[/s2|/s8]]\n"
        << "                                 Expose a device .qml's state over a\n"
        << "                                 WebSocket (default 0.0.0.0:4242), plus\n"
        << "                                 a browser UI at / (auto page unless\n"
        << "                                 --web-root or the doc's _webRoot);\n"
        << "                                 --ble: also over a BLE GATT link;\n"
        << "                                 --ble-phy: ask each link for a PHY (root)\n"
        << "  qorejs --serve-web <app.qml> [host:port] [--web-root <dir>]\n"
        << "                   [--device <doc.qml> | --shared-state <doc.qml>]\n"
        << "                   [--broadcast] [--no-ssr]\n"
        << "                                 Serve a Wui (import Wui) document, or a\n"
        << "                                 Tui Screen in a page of its own, to\n"
        << "                                 browsers, one session per tab (or one\n"
        << "                                 shared by all: --broadcast); pages are\n"
        << "                                 server-rendered unless --no-ssr\n"
        << "                                 (default 0.0.0.0:4242)\n"
        << "  qorejs --remote-state <host:port> <app.qml>\n"
        << "                                 Run app.qml against a remote\n"
        << "                                 --serve-state device\n"
        << "  qorejs --discover [seconds]    List qorejs hosts announced on the LAN\n"
        << "                                 (mDNS); --remote-ui/--remote-state\n"
        << "                                 accept mdns:<name> as the address\n"
        << "  qorejs --version\n"
        << "  qorejs --help\n";
}

// -----------------------------------------------------------------------------

// Pick the mode from the arguments, run it to the end and return the exit code.
static int run(QCoreApplication& app, const QStringList& args)
{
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
        OwnedRuntime rt = makeRuntime(QStringLiteral("<repl>"), args.mid(1));
        // With a terminal at both ends the Tui front-end, else the line reader.
#ifndef Q_OS_WASM
        const bool interactiveTty =
            ::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO);
#else
        const bool interactiveTty = false;
#endif
        int immediate = interactiveTty ? runReplTui(*rt.engine, *rt.tracker)
                                       : runRepl(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--serve") {
        if (args.size() < 2) {
            QTextStream(stderr)
                << "qorejs: --serve requires a .qml path\n";
            return 1;
        }
        OwnedRuntime rt = makeRuntime(QStringLiteral("<serve>"), args.mid(1));
        int immediate = runServe(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--remote-ui") {
        if (args.size() < 2) {
            QTextStream(stderr)
                << "qorejs: --remote-ui requires a host:port\n";
            return 1;
        }
        OwnedRuntime rt = makeRuntime(QStringLiteral("<remote-ui>"), args.mid(1));
        int immediate = runRemoteUi(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--serve-state") {
        if (args.size() < 2) {
            QTextStream(stderr)
                << "qorejs: --serve-state requires a .qml path\n";
            return 1;
        }
        OwnedRuntime rt = makeRuntime(QStringLiteral("<serve-state>"), args.mid(1));
        int immediate = runServeState(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--serve-web") {
        if (args.size() < 2) {
            QTextStream(stderr) << "qorejs: --serve-web requires a .qml path\n";
            return 1;
        }
        OwnedRuntime rt = makeRuntime(QStringLiteral("<serve-web>"), args.mid(1));
        int immediate = runServeWeb(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--remote-state") {
        // A word without a port is a host here, and a port for the serving modes. The document is
        // optional: the device may have one (§10.3).
        if (args.size() < 2) {
            QTextStream(stderr)
                << "qorejs: --remote-state requires <host:port> [app.qml]\n";
            return 1;
        }
        OwnedRuntime rt = makeRuntime(QStringLiteral("<remote-state>"), args.mid(1));
        int immediate = runRemoteState(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    if (first == "--discover") {
        OwnedRuntime rt = makeRuntime(QStringLiteral("<discover>"), args.mid(1));
        int immediate = runDiscover(*rt.engine, *rt.tracker);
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

        OwnedRuntime rt = makeRuntime(QStringLiteral("<eval>"), scriptArgs);
        int immediate = runJsEval(*rt.engine, *rt.tracker, source);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }

    QString path = first;
    QStringList scriptArgs = args.mid(1);

    OwnedRuntime rt = makeRuntime(path, scriptArgs);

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

// -----------------------------------------------------------------------------

int main(int argc, char** argv)
{
    // No "qml: " and no category in front.
    qSetMessagePattern(QStringLiteral("%{message}"));
    qInstallMessageHandler(scriptMessageHandler);

    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("qorejs");
    QCoreApplication::setApplicationVersion(QOREJS_VERSION);

#ifdef Q_OS_WASM
    {
        // A browser tab has no command line: the page picks the mode. exec() never returns there.
        registerWasmBuiltinModules();

        auto* engine = new QQmlEngine();
        auto* tracker = new EventTracker();   // not the engine's child: must outlive it
        RuntimeOptions opts;
        opts.scriptPath = QStringLiteral("<wasm-spike>");
        const QString appMode = wasmAppParam();
        opts.scriptArgs = QStringList{ wasmDeviceUrl() };
        if (appMode == QLatin1String("remote"))   // remote-state argv[2]
            opts.scriptArgs << wasmDocParam();
        opts.installPosixSignals = false; // no POSIX signals in the browser
        Runtime rt = installRuntimeOn(*engine, *tracker, opts);
        tracker->disableAutoQuit();       // same contract as the remote modes
        // "wui": documents from the page (plans/034-wui-github-pages.md); "remote": the home on a
        // phone (plans/027-wui-local-home.md); else the first spike.
        const int immediate =
              appMode == QLatin1String("wui")    ? runWasmWui(*rt.engine, *rt.tracker)
            : appMode == QLatin1String("remote") ? runWasmRemoteState(*rt.engine, *rt.tracker)
            :                                      runWasmSpike(*rt.engine, *rt.tracker);
        if (immediate >= 0)
            return immediate;
        return app.exec();
    }
#endif

    QStringList args = app.arguments();
    args.removeFirst(); // argv[0] = qorejs binary

    const int rc = run(app, args);   // its engine is gone when it returns
    if (JsWorker::abandonedThreads() > 0) {
        fflush(nullptr);
        std::_Exit(rc);
    }
    return rc;
}

// qoreml — a headless QtQml runtime (Qt core + QML, no QtQuick/QtGui).
//
// A minimal QML host: it creates a QQmlEngine on a QCoreApplication, loads a
// .qml file, and runs the event loop. It knows nothing about TUI or any other
// module — `import Tui` (or anyone else's non-QtQuick module) resolves
// through the standard QML import path, augmented by the modules installed with
// this binary, -I and $QML_IMPORT_PATH.
//
// Unlike the stock `qml` tool it links neither QtGui nor QtQuick, so it starts
// with no QPA platform and cannot instantiate QtQuickQ types — by design. It is
// the leanest possible host for non-visual QML and custom-render modules like
// the standalone `Tui` terminal widget set.
//
// qorejs is the batteries-included sibling (same engine + system bindings and
// JS globals); qoreml is the bare runtime.

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTextStream>
#include <QUrl>

#ifndef QOREML_VERSION
#define QOREML_VERSION "0.0.0"
#endif

// -----------------------------------------------------------------------------

// Qt routes console.log to stderr by default; route debug/info to stdout and
// warn/error to stderr so scripts behave like a normal CLI (matches qorejs).
static void messageHandler(QtMsgType type, const QMessageLogContext&,
                           const QString& msg)
{
    switch (type) {
    case QtDebugMsg:
    case QtInfoMsg:
        QTextStream(stdout) << msg << "\n";
        break;

    default:
        QTextStream(stderr) << msg << "\n";
        break;
    }
}

// -----------------------------------------------------------------------------

static void printUsage(QTextStream& out)
{
    out << "qoreml " QOREML_VERSION " — headless QtQml runtime (no QtQuick/QtGui)\n"
           "\n"
           "Usage:\n"
           "  qoreml [-I <import-dir>]... <file.qml>\n"
           "  qoreml --help | --version\n"
           "\n"
           "Options:\n"
           "  -I <dir>     Add a QML import path (repeatable). $QML_IMPORT_PATH\n"
           "               (colon-separated) is also honoured. The modules installed\n"
           "               with qoreml need neither.\n"
           "\n"
           "Exits via Qt.quit() / Qt.exit(code) from the loaded QML.\n";
}

// -----------------------------------------------------------------------------

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    qInstallMessageHandler(messageHandler);

    QStringList importPaths;
    QString file;
    const QStringList args = QCoreApplication::arguments();

    for (int i = 1; i < args.size(); ++i) {
        const QString& a = args.at(i);
        if (a == QStringLiteral("--help") || a == QStringLiteral("-h")) {
            QTextStream out(stdout);
            printUsage(out);
            return 0;
        }

        if (a == QStringLiteral("--version")) {
            QTextStream(stdout) << "qoreml " QOREML_VERSION "\n";
            return 0;
        }

        if (a == QStringLiteral("-I")) {
            if (i + 1 >= args.size()) {
                QTextStream(stderr) << "qoreml: -I requires a directory\n";
                return 2;
            }

            importPaths << args.at(++i);
            continue;
        }

        if (file.isEmpty()) {
            file = a;
        } else {
            QTextStream(stderr) << "qoreml: unexpected argument: " << a << "\n";
            return 2;
        }
    }

    if (file.isEmpty()) {
        QTextStream out(stderr);
        printUsage(out);
        return 2;
    }

    QQmlEngine engine;

    // Qt.quit() / Qt.exit(code) from QML terminate the loop (what the stock
    // `qml` tool wires up). Without this, those calls are silent no-ops.
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QCoreApplication::quit);
    QObject::connect(&engine, &QQmlEngine::exit, &app,
                     [&app](int code) { app.exit(code); });

    // The modules beside this binary, as qorejs finds them: qml/ in a build tree, and
    // where an install to any prefix puts them.
    const QString here = QCoreApplication::applicationDirPath();
    engine.addImportPath(here + QStringLiteral("/qml"));
    engine.addImportPath(here + QStringLiteral("/../" QOREML_QML_RELDIR));

    // Then $QML_IMPORT_PATH, then -I (so -I wins on conflict).
    const QString envPaths =
        QProcessEnvironment::systemEnvironment().value(QStringLiteral("QML_IMPORT_PATH"));
    if (!envPaths.isEmpty()) {
        // Backwards: each path added goes in front of the ones before it.
        const auto paths = envPaths.split(QLatin1Char(':'), Qt::SkipEmptyParts);
        for (auto it = paths.crbegin(); it != paths.crend(); ++it)
            engine.addImportPath(*it);
    }

    for (const QString& p : std::as_const(importPaths))
        engine.addImportPath(p);

    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        QTextStream(stderr) << "qoreml: cannot open " << file << ": "
                            << f.errorString() << "\n";
        return 1;
    }
    QByteArray src = f.readAll();
    f.close();

    // Strip a shebang line if present (the QML parser rejects `#!`). Comment
    // out up to the newline; a shebang-only file (no newline) becomes "//".
    if (src.startsWith("#!")) {
        const int nl = src.indexOf('\n');
        src.replace(0, nl >= 0 ? nl : src.size(), QByteArray("//"));
    }

    QQmlComponent component(&engine);
    component.setData(src, QUrl::fromLocalFile(QFileInfo(file).absoluteFilePath()));

    if (component.isError()) {
        for (const auto& e : component.errors())
            QTextStream(stderr) << "qoreml: " << e.toString() << "\n";
        return 1;
    }

    QObject* root = component.create();  // a `Screen { }` self-starts here
    if (!root || component.isError()) {
        for (const auto& e : component.errors())
            QTextStream(stderr) << "qoreml: " << e.toString() << "\n";
        return 1;
    }

    root->setParent(&engine);

    return app.exec();
}

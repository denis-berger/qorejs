// qorelog-qml-app — a C++ Qt app with a QML layer, both logging into the ONE
// process-wide LogCore. libqorelog.so is shared, so the app (linking
// QoreLog::Core) and the `Log` QML plugin (dlopen'd by `import Log`) reach the
// same instance: one history ring, one backend list, one handler chain.
//
// What it shows:
//   - a plain QQmlEngine (no QtQuick) finding the installed `Log` module via
//     QoreLog_QML_DIR from find_package(QoreLog) — or QML_IMPORT_PATH;
//   - C++ qC* records visible from QML (Log.history()) and QML Log.get()
//     records visible from C++ (LogCore::snapshot()).
//
//   qorelog-qml-app   → exit 0 iff both sides saw each other's records
#include <qorelog/log-core.h>

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QScopedPointer>

#include <cstdio>

Q_LOGGING_CATEGORY(lcCore, "core")

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);

    // Install from C++ up front so records logged before any `import Log` are
    // captured too. (The Log singleton calls installOnce() itself; it's idempotent.)
    QoreLog::LogCore::installOnce();
    auto* core = QoreLog::LogCore::instance();
    qCInfo(lcCore) << "hello from C++";

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral(QORELOG_QML_DIR));
    QQmlComponent comp(&engine, QUrl(QStringLiteral("qrc:/main.qml")));
    QScopedPointer<QObject> root(comp.create());
    if (!root) {
        std::fprintf(stderr, "%s\n", qPrintable(comp.errorString()));
        return 2;
    }

    bool sawQml = false;
    for (const QoreLog::LogRecord& r : core->snapshot())
        sawQml = sawQml || (r.category == QLatin1String("ui") && r.msg == QLatin1String("hello from QML"));
    const bool sawCpp = root->property("sawCpp").toBool();

    std::printf("C++ saw the QML record: %s\nQML saw the C++ record: %s\n",
                sawQml ? "yes" : "no", sawCpp ? "yes" : "no");
    return sawQml && sawCpp ? 0 : 1;
}

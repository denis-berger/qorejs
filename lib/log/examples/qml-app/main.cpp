// C++ and QML (`import Log`) share one LogCore: each side sees the other's
// records in the history ring.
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

    // Before any `import Log`, so earlier records are captured too.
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

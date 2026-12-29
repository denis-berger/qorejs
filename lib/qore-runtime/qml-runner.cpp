#include "qml-runner.h"
#include "event-tracker.h"
#include "runner.h"

#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTextStream>
#include <QUrl>

// -----------------------------------------------------------------------------

int runQmlFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        QTextStream(stderr) << "qorejs: cannot open " << path << ": "
                            << f.errorString() << "\n";
        return 1;
    }
    QByteArray src = f.readAll();
    f.close();

    maskShebang(src);

    QQmlComponent component(&engine);
    QUrl url = QUrl::fromLocalFile(QFileInfo(path).absoluteFilePath());
    component.setData(src, url);

    if (component.isError()) {
        for (const auto& e : component.errors()) {
            QTextStream(stderr) << "qorejs: " << e.toString() << "\n";
        }
        return 1;
    }

    QObject* root = component.create();
    if (!root || component.isError()) {
        for (const auto& e : component.errors()) {
            QTextStream(stderr) << "qorejs: " << e.toString() << "\n";
        }
        return 1;
    }
    // It lives as long as the engine.
    root->setParent(&engine);

    // No topLevelFinished(): the tracker does not know the timers, handlers and bindings of a document,
    // and would end it. Only exit() and Qt.quit() do.
    (void)tracker;
    return -1;
}

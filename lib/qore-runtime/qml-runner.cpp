#include "qml-runner.h"
#include "event-tracker.h"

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

    // Strip shebang if present (QML parser doesn't understand `#!`).
    if (src.startsWith("#!")) {
        int nl = src.indexOf('\n');
        if (nl >= 0)
            src.replace(0, nl, QByteArray("//"));
    }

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
    // Parent root to engine so it lives as long as the engine does.
    root->setParent(&engine);

    // NOTE: deliberately do NOT call tracker.topLevelFinished() here. QML
    // mode is for declarative state — timers, signal handlers, and property
    // bindings on the root object are invisible to EventTracker but must
    // keep the loop alive. Exit on explicit exit() / Qt.quit() only.
    (void)tracker;
    return -1;
}

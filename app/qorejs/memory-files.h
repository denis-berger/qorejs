#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

class QQmlEngine;

// Files that exist in this process only: generated QML modules, documents from a device. In a
// temporary directory they would stay behind when the process is killed, which is how a host
// normally ends, and each start would add to Qt's QML disk cache.
//
// JS global in the embedded hosts:
//   var root = __qoreMountFiles({ "State/qmldir": text, "app.qml": text });
//   // root is a Qt resource directory, ":/qore-memory/<n>"
//
// Read-only, and there until the process ends. Throws if it cannot be done.
class MemoryFiles : public QObject {
    Q_OBJECT

public:
    explicit MemoryFiles(QQmlEngine& engine);
    Q_INVOKABLE QString mount(const QVariantMap& files);

private:
    QQmlEngine& m_engine;
};

void installMemoryFiles(QQmlEngine& engine);

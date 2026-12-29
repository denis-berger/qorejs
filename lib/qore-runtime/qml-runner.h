#pragma once

#include <QString>

class QQmlEngine;
class EventTracker;

// Loads a .qml file and makes its root object. -1: go on with the event loop. Else the exit code of the
// process.
int runQmlFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path);

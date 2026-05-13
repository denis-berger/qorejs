#pragma once

#include <QString>

class QQmlEngine;
class EventTracker;

// Loads a .qml file via QQmlComponent, creates its root object. The root is
// typically a QtObject whose Component.onCompleted runs the script body.
// Returns process exit code on immediate error; -1 means keep running.
int runQmlFile(QQmlEngine& engine, EventTracker& tracker,
               const QString& path);

#pragma once

#include <QString>

class QQmlEngine;
class EventTracker;

// Loads a .js file, strips the shebang if any, evaluates it on the engine.
// Returns the process exit code that should be used if evaluation produced
// an uncaught error; returns -1 to indicate "continue running the event
// loop". Marks topLevelFinished() on the tracker so auto-quit can trigger.
int runJsFile(QQmlEngine& engine, EventTracker& tracker,
              const QString& path);

// Evaluates a JS string via `qorejs -e '...'`.
int runJsEval(QQmlEngine& engine, EventTracker& tracker,
              const QString& source);

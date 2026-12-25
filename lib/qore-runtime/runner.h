#pragma once

#include <QByteArray>
#include <QString>

class QQmlEngine;
class EventTracker;
struct JsOutcome;

// Turns a leading `#!` into `//`: V4 and the QML parser reject a shebang, and
// this way every position in the file stays what it was.
void maskShebang(QByteArray& source);

// The exit code for a main script that ended like this: -1 when it did not
// throw, else 1 after printing the error, or the code a hard exit carries.
int exitCodeOf(const JsOutcome& outcome);

// Loads a .js file, strips the shebang if any, evaluates it on the engine.
// Returns the process exit code that should be used if evaluation produced
// an uncaught error; returns -1 to indicate "continue running the event
// loop". Marks topLevelFinished() on the tracker so auto-quit can trigger.
int runJsFile(QQmlEngine& engine, EventTracker& tracker,
              const QString& path);

// Evaluates a JS string via `qorejs -e '...'`.
int runJsEval(QQmlEngine& engine, EventTracker& tracker,
              const QString& source);

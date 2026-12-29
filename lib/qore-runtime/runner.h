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

// Runs a .js file as the main script and tells the tracker that the top level has finished. -1: go on
// with the event loop. Else the exit code of the process.
int runJsFile(QQmlEngine& engine, EventTracker& tracker,
              const QString& path);

// Evaluates a JS string via `qorejs -e '...'`.
int runJsEval(QQmlEngine& engine, EventTracker& tracker,
              const QString& source);

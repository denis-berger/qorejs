#pragma once

#include <QString>

class QQmlEngine;
class EventTracker;

// The remote modes: docs/tui/14-remote.md, docs/tui/15-device-state.md, docs/wui/README.md. At the
// SCREEN seam what a screen draws goes over the wire, at the STATE seam the state of a device, and
// the client draws. Each mode runs an embedded document, which finds the rest of the command line
// in `argv`. Returns >= 0: exit with this code; -1: enter the event loop.

// --serve <app.qml> [address]
int runServe(QQmlEngine& engine, EventTracker& tracker);

// --remote-ui <address>
int runRemoteUi(QQmlEngine& engine, EventTracker& tracker);

// --serve-state <device.qml> [address] ...
int runServeState(QQmlEngine& engine, EventTracker& tracker);

// --remote-state <address> [app.qml]
int runRemoteState(QQmlEngine& engine, EventTracker& tracker);

// --serve-web <app.qml> [address] ...
int runServeWeb(QQmlEngine& engine, EventTracker& tracker);

// --discover [seconds]
int runDiscover(QQmlEngine& engine, EventTracker& tracker);

// Runs a JS host from the resources. Returns the same: 1 on failure, else -1.
int runEmbeddedJsHost(QQmlEngine& engine, const QString& qrcPath);

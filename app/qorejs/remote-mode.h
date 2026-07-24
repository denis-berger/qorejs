#pragma once

class QQmlEngine;
class EventTracker;

// Remote Tui run modes — the binary side of the "one QML document, run local or
// across a network" seam (plans/tui-terminal-abstraction.md §7). Both load an
// embedded qrc document and return the runner convention: >= 0 means "exit now
// with this code", -1 means "enter the event loop" (main() does app.exec()).

// `qorejs --serve <app.qml> [host:port]` — listen on host:port (default set by
// the caller's argv), serve the given Screen-rooted .qml to each client over a
// StreamTty socket; the host stays up across sessions. argv is preset by
// makeRuntime (argv[1] = app.qml, argv[2] = host:port).
int runServe(QQmlEngine& engine, EventTracker& tracker);

// `qorejs --remote-ui <host:port>` — connect to a --serve host and render its
// Screen to the local terminal, forwarding keystrokes/resize back. argv[1] =
// host, argv[2] = port (main.cpp splits the host:port token).
int runRemoteUi(QQmlEngine& engine, EventTracker& tracker);

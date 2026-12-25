#pragma once

#include <QString>

class QQmlEngine;
class EventTracker;

// Remote run modes — the binary side of the "one QML document, run local or
// across a network" seam. Two seams, two pairs of modes:
//   * the SCREEN seam (--serve / --remote-ui, plans/011-tui-terminal-abstraction.md
//     §7): the terminal is the cut — rendered ANSI crosses the wire.
//   * the STATE seam (--serve-state / --remote-state, plans/009-tui-remote.md §6):
//     the import is the cut — device state crosses the wire and the client
//     renders locally against codegen'd proxies.
// All four load an embedded qrc document and return the runner convention:
// >= 0 means "exit now with this code", -1 means "enter the event loop"
// (main() does app.exec()).

// `qorejs --serve <app.qml> [host:port]` — listen on host:port (default set by
// the caller's argv), serve the given Screen-rooted .qml to each client over a
// StreamTty socket; the host stays up across sessions. argv is preset by
// makeRuntime (argv[1] = app.qml, argv[2] = host:port).
int runServe(QQmlEngine& engine, EventTracker& tracker);

// `qorejs --remote-ui <host:port>` — connect to a --serve host and render its
// Screen to the local terminal, forwarding keystrokes/resize back. argv[1] =
// host, argv[2] = port (main.cpp splits the host:port token).
int runRemoteUi(QQmlEngine& engine, EventTracker& tracker);

// `qorejs --serve-state <device.qml> [host:port]` — load the device .qml
// headless and expose its QMetaObject state (properties, signals, an allow-list
// of methods) over one Qore.HttpServer WebSocket at /device. No UI here.
// argv[1] = device.qml, argv[2] = host:port (default 0.0.0.0:4242).
int runServeState(QQmlEngine& engine, EventTracker& tracker);

// `qorejs --remote-state <host:port> <app.qml>` — connect to a --serve-state
// device, codegen the `Device` proxy module from the InterfaceDesc it sends,
// then load app.qml locally against it. argv is passed through VERBATIM
// (argv[1] = host:port, argv[2] = app.qml) — unlike --remote-ui, the host
// script parses the host:port token itself. disableAutoQuit() here replaces the
// script-level setInterval keep-alive the example host carried: a dropped link
// must freeze the UI (plans/009-tui-remote.md §10.8), not end the process.
int runRemoteState(QQmlEngine& engine, EventTracker& tracker);

// `qorejs --serve-web <app.qml> [host:port] [--web-root <dir>]` — serve a Wui
// document (plans/020-wui.md) to browsers: one Session per WebSocket connection,
// the socket handed to the document's root Page as its sync channel. argv is
// passed through verbatim; the host script parses it.
int runServeWeb(QQmlEngine& engine, EventTracker& tracker);

// `qorejs --discover [seconds]` — list the qorejs hosts announced on the LAN
// over mDNS/DNS-SD (Avahi, plans/027-wui-local-home.md §6) and exit.
int runDiscover(QQmlEngine& engine, EventTracker& tracker);

// Evaluate an embedded (qrc) JS host document on the engine. Shared by the
// remote modes and the WebAssembly spike host (wasm-mode.cpp). Runner
// convention: 1 on failure, -1 for "enter the event loop".
int runEmbeddedJsHost(QQmlEngine& engine, const QString& qrcPath);

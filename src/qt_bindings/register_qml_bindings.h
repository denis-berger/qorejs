#pragma once

// Registers qorejs's async Qt bindings (Process, TcpSocket, ...) as declarative
// QML types under the `Qore` module, so qorejs .qml scripts can write
// `Process {}`, `TcpSocket {}`, etc. after `import Qore 1.0`.
//
// These live in their own URI (not `Tui`) so they don't collide with the
// standalone Tui QML plugin — which is host-agnostic and deliberately free of
// any qorejs-core (EventTracker) dependency. Their JS-global `new QProcess()`
// forms are registered separately in register_all.cpp and are unaffected.
void registerQmlBindings();

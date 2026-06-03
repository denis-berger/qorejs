#pragma once

// Registers dosjs's async Qt bindings (Process, TcpSocket, ...) as declarative
// QML types under the `Dos` module, so dosjs .qml scripts can write
// `Process {}`, `TcpSocket {}`, etc. after `import Dos 1.0`.
//
// These live in their own URI (not `Tui`) so they don't collide with the
// standalone Tui QML plugin — which is host-agnostic and deliberately free of
// any dosjs-core (EventTracker) dependency. Their JS-global `new QProcess()`
// forms are registered separately in register_all.cpp and are unaffected.
void registerQmlBindings();

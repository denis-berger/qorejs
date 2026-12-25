#pragma once

#include <QObject>

// Persistence bridge for the wasm host's IDBFS mount (the offline start's
// interface cache, plans/027-wui-local-home.md §4/§3.A). The page mounts IDBFS
// and loads it BEFORE main() (wui-wasm.html preRun); writes land in the
// in-memory FS, so whoever writes calls persist() to flush them to IndexedDB.
// Exposed to JS as the global `WasmFs` (wasm-mode.cpp).
class WasmFs : public QObject {
    Q_OBJECT
public:
    explicit WasmFs(QObject* parent = nullptr) : QObject(parent) {}

    // FS.syncfs(false): memory -> IndexedDB. Fire-and-forget; a failure is
    // logged to the console (the cache is an optimisation, never required).
    Q_INVOKABLE void persist();
};

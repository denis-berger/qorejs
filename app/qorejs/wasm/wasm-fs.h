#pragma once

#include <QObject>

// The global `WasmFs`. The page mounts IDBFS before main(), for the cache of interfaces
// (plans/027-wui-local-home.md §4). What is written there is in memory only until persist().
class WasmFs : public QObject {
    Q_OBJECT
public:
    explicit WasmFs(QObject* parent = nullptr) : QObject(parent) {}

    // Does not wait. A failure goes to the console.
    Q_INVOKABLE void persist();
};

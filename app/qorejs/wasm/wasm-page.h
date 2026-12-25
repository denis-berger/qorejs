#pragma once

#include <QObject>
#include <QString>

// Engine -> page events for the wasm host (plans/027-wui-local-home.md §6):
// notify() calls the page's `window.__qoreOnHostEvent(event, detail)` if the
// page defines one, else does nothing. remote-state-host.js reports
// "unauthorized" through it so wui-wasm.html can ask for a pairing token.
// Exposed to JS as the global `WasmPage` (wasm-mode.cpp).
class WasmPage : public QObject {
    Q_OBJECT
public:
    explicit WasmPage(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE void notify(const QString& event, const QString& detail);
};

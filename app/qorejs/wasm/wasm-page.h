#pragma once

#include <QObject>
#include <QString>

// The global `WasmPage`: notify() calls window.__qoreOnHostEvent(event, detail), if the page has it.
// On "unauthorized", from remote-state-host.js, wui-wasm.html asks for a token.
class WasmPage : public QObject {
    Q_OBJECT
public:
    explicit WasmPage(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE void notify(const QString& event, const QString& detail);
};

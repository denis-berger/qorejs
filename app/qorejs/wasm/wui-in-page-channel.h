#pragma once

#include <QObject>
#include <QString>

// The in-page frame bridge for the WebAssembly host (plans/027-wui-local-home.md
// §8.2): a `Page.channel` with no socket under it. WuiSync and the browser
// patcher (lib/web/wui.js) share one page, so frames cross by function call:
//
//   out: send(text)          -> window.__qoreWuiOnFrame(text)  (page JS)
//   in:  Module.qoreWuiSend  -> message(text)                  (embind export)
//
// Satisfies WuiSync::attach's duck-type (send(QString) + message(QString)).
// The channel never closes, so there is no `closed` signal (optional there).
//
// wasm-only: this directory sits outside app/qorejs's (non-recursive) source
// glob and is added by the EMSCRIPTEN block of app/qorejs/CMakeLists.txt.
class WuiInPageChannel : public QObject {
    Q_OBJECT
public:
    explicit WuiInPageChannel(QObject* parent = nullptr);
    ~WuiInPageChannel() override;

    Q_INVOKABLE void send(const QString& text);

    // The live channel the embind export delivers to (one per page).
    static WuiInPageChannel* instance();

signals:
    void message(const QString& text);
};

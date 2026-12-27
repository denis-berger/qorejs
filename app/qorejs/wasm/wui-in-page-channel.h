#pragma once

#include <QHash>
#include <QObject>
#include <QString>

// The in-page frame bridge for the WebAssembly host (plans/027-wui-local-home.md
// §8.2): a `Page.channel` with no socket under it. WuiSync and the browser
// patcher (lib/web/wui.js) are in one browser tab, so frames cross by function call:
//
//   out: send(text)            -> window.__qoreWuiOnFrame(text, id)  (page JS)
//   in:  __qoreWuiSend(text, id) -> message(text)                    (embind export)
//
// `id` tells the channels of a page apart: one per document it shows
// (plans/034-wui-github-pages.md). A page with a single one leaves it out, that is
// the channel "". What comes for a channel that is gone is dropped.
//
// Satisfies WuiSync::attach's duck-type (send(QString) + message(QString)).
// The channel never closes, so there is no `closed` signal (optional there).
//
// wasm-only: this directory sits outside app/qorejs's (non-recursive) source
// glob and is added by the EMSCRIPTEN block of app/qorejs/CMakeLists.txt.
class WuiInPageChannel : public QObject {
    Q_OBJECT
public:
    explicit WuiInPageChannel(const QString& id = QString(), QObject* parent = nullptr);
    ~WuiInPageChannel() override;

    Q_INVOKABLE void send(const QString& text);

    // The live channel of that name, which the embind export delivers to.
    static WuiInPageChannel* find(const QString& id);

signals:
    void message(const QString& text);

private:
    QString m_id;
};

// The global `WuiChannels` of wasm-wui.js. They belong to no engine's collector: a
// channel lives until drop(), because a session holds it as well as the host script.
class WuiInPageChannels : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    Q_INVOKABLE QObject* make(const QString& id);
    // From the event loop, after a session that was destroyed before it.
    Q_INVOKABLE void drop(const QString& id);
};

#pragma once

#include <QHash>
#include <QObject>
#include <QString>

// A `Page.channel` without a socket (plans/027-wui-local-home.md §8.2): WuiSync and the patcher,
// lib/web/wui.js, are in the same browser tab, so frames cross by function call:
//
//   out: send(text)            -> window.__qoreWuiOnFrame(text, id)
//   in:  __qoreWuiSend(text, id) -> message(text)                    (embind)
//
// `id` tells the channels of a page apart, one per document (plans/034-wui-github-pages.md). A page
// with a single one leaves it out, that is the channel "". What comes for one that is gone is
// dropped. A channel never closes, so there is no `closed`.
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

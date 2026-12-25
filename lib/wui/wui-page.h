#pragma once

#include "wui-element.h"
#include "wui-router.h"
#include "wui-viewport.h"

#include <QPointer>

class WuiSync;

// The root of a Wui document (plans/020-wui.md §5.3 page chrome, §11.2). Owns the
// sync core: give it a `channel` and it mirrors its whole tree over it.
//
// `channel` is duck-typed so this plugin links nothing but Core+Qml: any
// QObject with a `send(text)` method and a `message(QString)` signal will do —
// in practice the server-side WebSocket wrapper `--serve-web` hands each
// session as an INITIAL property (the screen seam's ttyDevice shape). An
// optional `closed(...)` signal ends that peer; the document lives on.
//
// `attach(channel)` adds a peer later: a browser resuming a session within the
// host's grace period (it gets a full re-dump — same node ids, same epochs), or
// one more viewer of a `broadcast` document (one document, every viewer sees
// and drives it). Without `broadcast`, a new peer replaces the old one.
//
// `principal` is who the connection authenticated as (empty when the host has
// no credentials configured, and in broadcast mode) — the document branches on
// it. `viewers` counts the browsers currently showing the page.
class WuiPage : public WuiElement {
    Q_OBJECT
    QML_NAMED_ELEMENT(Page)

    Q_PROPERTY(QStringList stylesheets MEMBER m_stylesheets NOTIFY stylesheetsChanged)
    // Scripts the browser loads beside the patcher — where client hooks are
    // registered (§9.8a). Relative to the web root, like stylesheets. A script
    // cannot be unloaded: dropping one from the list stops nothing.
    Q_PROPERTY(QStringList scripts MEMBER m_scripts NOTIFY scriptsChanged)
    Q_PROPERTY(QObject* channel READ channel WRITE setChannel NOTIFY channelChanged)
    Q_PROPERTY(QString principal MEMBER m_principal NOTIFY principalChanged)
    Q_PROPERTY(bool broadcast MEMBER m_broadcast NOTIFY broadcastChanged)
    Q_PROPERTY(int viewers READ viewers NOTIFY viewersChanged)

public:
    explicit WuiPage(QObject* parent = nullptr);
    ~WuiPage() override;

    QObject* channel() const { return m_channel; }
    void setChannel(QObject* ch);
    Q_INVOKABLE void attach(QObject* channel);
    // Server-side first paint (plans/020-wui.md §9.13b), for a host answering a
    // browser's page request: the document as HTML + the state the browser
    // hydrates it from — {html, rootAttrs, title, stylesheets, state}. `href`
    // (the request's path + query) is applied to a path-mode Router first, and
    // `breakpoint` (-1 none, -2 unknown) to a Viewport — both skipped in a
    // broadcast document, whose route and layout are not one viewer's.
    // `loc` (the remembered full href, from the tab's wui_loc cookie) is
    // applied to a hash-mode Router: the fragment is never sent, so a hash
    // route renders from the last location the browser reported — the `env`
    // handshake corrects a stale guess after connect. A hash-mode result also
    // carries `loc` (the route's href, "#/…"), which the patcher compares to
    // the address bar and, on mismatch, holds the veil for.
    Q_INVOKABLE QVariantMap render(const QString& href, int breakpoint,
                                   const QString& loc = QString());
    // Every client script this document names — Page.scripts plus each
    // element's scripts over the effective (slot-expanded) tree, deduped,
    // first occurrence first. For the host's language-floor check
    // (docs/wui/spec.md §3.2): a browser parses syntax V4 cannot, so the
    // host compiles each file (parse, never run) and warns.
    Q_INVOKABLE QStringList clientScripts() const;
    bool isBroadcast() const { return m_broadcast; }
    int viewers() const;
    // The browser whose event is being handled, as an opaque token (> 0) —
    // 0 outside an event handler (a Timer, a device signal). With
    // Element.push(name, data, viewer) a component answers that browser only
    // (plans/020-wui.md §9.12a rule 14); hasViewer() says whether it is still
    // attached — and shows `element`, when one is named: with
    // `Router.perViewer` not every viewer has every element. viewersOf() counts
    // those who do; `viewers` notifies when that changes, too.
    Q_INVOKABLE int actingViewer() const;
    Q_INVOKABLE bool hasViewer(int viewer, QObject* element = nullptr) const;
    Q_INVOKABLE int viewersOf(QObject* element) const;

    void componentComplete() override;

    // Wiring for the non-node helpers (each registers itself on completion).
    WuiRouter* router() const { return m_router; }
    void setRouter(WuiRouter* r);
    WuiViewport* viewport() const { return m_viewport; }
    void setViewport(WuiViewport* v);
    void deliverFocus(WuiElement* el);                    // WuiElement::focus()
    void deliverPushes(WuiElement* el);                   // WuiElement::push()
    void deliverModal(WuiElement* el, bool show);         // WuiElement::showModal()/close()
    void navigated(const WuiRouter::Location& to, bool replace);    // Router.navigate()
    void historyBack();                                   // Router.back()
    void mediaChanged();                                  // Viewport.breakpoints

signals:
    void stylesheetsChanged();
    void scriptsChanged();
    void channelChanged();
    void principalChanged();
    void broadcastChanged();
    void viewersChanged();
    // A browser connection closed (any reason). The document lives on: the
    // host decides when it ends (grace period, broadcast).
    void closed();
    // … closed by the page itself after repeated protocol violations (§9.9b
    // rule 6): the host ends the session at once, no grace.
    void refused();
    void routerChanged();

private:
    QStringList m_stylesheets;
    QStringList m_scripts;
    QPointer<QObject> m_channel;
    QString m_principal;
    bool m_broadcast = false;
    WuiSync* m_sync = nullptr;
    QPointer<WuiRouter> m_router;
    QPointer<WuiViewport> m_viewport;
};

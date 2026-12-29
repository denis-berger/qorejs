#pragma once

#include "wui-element.h"
#include "wui-router.h"
#include "wui-viewport.h"

#include <QPointer>

class WuiSync;

// The root of a Wui document. Owns the sync core: give it a `channel` and it mirrors its whole tree
// over it.
//
// `channel` is duck-typed, so that this plugin links nothing but Core+Qml: any QObject with a
// `send(text)` method and a `message(QString)` signal, in practice the WebSocket wrapper that
// `--serve-web` sets as an INITIAL property. An optional `closed(...)` signal ends that peer; the
// document lives on.
//
// `attach(channel)` adds a peer later: a browser that resumes within the host's grace period, or one
// more viewer of a `broadcast` document. Without `broadcast` a new peer replaces the old one.
//
// `principal` is who the connection authenticated as, empty without credentials and in broadcast
// mode. `viewers` counts the browsers showing the page.
class WuiPage : public WuiElement {
    Q_OBJECT
    QML_NAMED_ELEMENT(Page)

    Q_PROPERTY(QStringList stylesheets MEMBER m_stylesheets NOTIFY stylesheetsChanged)
    // Scripts the browser loads beside the patcher, where client hooks are registered. Relative to
    // the web root. Dropping one from the list stops nothing: a script cannot be unloaded.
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
    // Server-side first paint, for a host answering a page request: {html, rootAttrs, title,
    // stylesheets, state}, with `state` for the browser to hydrate it from. `href` (path + query) is
    // applied to a path-mode Router first, `breakpoint` (-1 none, -2 unknown) to a Viewport, neither
    // in a broadcast document, whose route and layout are not one viewer's.
    // `loc` is for a hash-mode Router: a fragment is never sent, so what is rendered is the last
    // location the browser reported (the tab's wui_loc cookie). The result has `loc` too then, the
    // route's href: when the address bar says another, the patcher holds the veil until the `env`
    // handshake has corrected it.
    Q_INVOKABLE QVariantMap render(const QString& href, int breakpoint,
                                   const QString& loc = QString());
    // Every client script the document names (Page.scripts and those of its elements), once each: for
    // the host's language-floor check (docs/wui/spec.md §3.2).
    Q_INVOKABLE QStringList clientScripts() const;
    bool isBroadcast() const { return m_broadcast; }
    int viewers() const;
    // The browser whose event is being handled, as an opaque token (> 0), or 0 outside an event
    // handler; for Element.push(name, data, viewer). hasViewer(): is it still attached and, when an
    // `element` is named, does it have that? With `Router.perViewer` not every viewer has every
    // element: viewersOf() counts those who do, and `viewers` notifies when that changes, too.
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
    // A browser connection closed (any reason). The document lives on: the host decides when it ends.
    void closed();
    // … closed by the page after repeated violations of the protocol: the host ends the session at
    // once, without grace.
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

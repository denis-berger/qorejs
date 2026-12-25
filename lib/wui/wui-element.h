#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QQmlListProperty>
#include <QQmlParserStatus>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QtQmlIntegration>

// One HTML element, server side (plans/020-wui.md §5.1, §9.4a band 1). A near-empty
// property bag: the browser renders, this only holds state the sync core
// (WuiSync) mirrors. Registered as `Element` — the escape hatch for an
// unmirrored tag (`Element { tag: "dialog" }`) AND the base every generated
// element file extends (`Div.qml` = `Element { tag: "div" }`, see codegen.js).
//
// Children route like TuiItem (quirk #27): an Element child joins the visual
// tree, anything else (Timer, Connections, a Qore binding) is a resource. A
// Repeater or Route child is a SLOT: its delegates take its place among the
// element's children, in declaration order (`Ul { Li {}  Repeater {}  Li {} }`).
class WuiSlot;

class WuiElement : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Element)

    Q_PROPERTY(QString tag MEMBER m_tag NOTIFY tagChanged)
    // band 1 — the global attributes (§9.4a). Every one of these is mirrored;
    // their wire routes live in wui-schema.json's "base".
    Q_PROPERTY(QString text MEMBER m_text NOTIFY textChanged)
    Q_PROPERTY(QString html MEMBER m_html NOTIFY htmlChanged)
    Q_PROPERTY(QStringList classes MEMBER m_classes NOTIFY classesChanged)
    Q_PROPERTY(bool visible MEMBER m_visible NOTIFY visibleChanged)
    Q_PROPERTY(QString title MEMBER m_title NOTIFY titleChanged)
    Q_PROPERTY(QVariant tabIndex MEMBER m_tabIndex NOTIFY tabIndexChanged)
    Q_PROPERTY(QVariantMap css MEMBER m_css NOTIFY cssChanged)
    Q_PROPERTY(QVariantMap attrs MEMBER m_attrs NOTIFY attrsChanged)
    // §9.8a: the name of a client hook (a JS object the app registers with
    // Wui.hook(name, {...}) in a script listed in Page.scripts). The browser
    // runs its mounted/updated/destroyed/received around this node.
    Q_PROPERTY(QString hook MEMBER m_hook NOTIFY hookChanged)
    // Stylesheets this element needs (URLs, relative to the app root). The
    // browser puts every live element's `styles` in <head> — first use first,
    // before Page.stylesheets so the app's own rules win — and drops one when
    // no live element names it any more. How a component (a module's
    // `CliView`) brings its own CSS: `styles: ["_qore/mod/CliWeb/cli.css"]`,
    // served from the module's qrc `web/` folder (plans/020-wui.md §9.14).
    Q_PROPERTY(QStringList styles MEMBER m_styles NOTIFY stylesChanged)
    // Client scripts this element needs (URLs, relative to the app root). The
    // browser loads each ONCE when first named — a script cannot be unloaded,
    // so (unlike `styles`) one is never dropped when no live element names it.
    // How a component brings its own hooks: the module serves them from
    // /_qore/mod/, the element names them here (plans/020-wui.md §9.14).
    Q_PROPERTY(QStringList scripts MEMBER m_scripts NOTIFY scriptsChanged)

    Q_PROPERTY(QQmlListProperty<QObject> data READ data)
    Q_CLASSINFO("DefaultProperty", "data")

public:
    explicit WuiElement(QObject* parent = nullptr);
    ~WuiElement() override;

    QString tag() const { return m_tag; }
    bool isVisible() const { return m_visible; }
    QStringList scripts() const { return m_scripts; }

    QQmlListProperty<QObject> data();
    // The effective children: declared elements with every Repeater slot
    // expanded to its current delegates.
    const QList<WuiElement*>& childElements() const { return m_children; }
    WuiElement* parentElement() const { return m_parentElement; }
    // Which slot (Repeater, Route) produced this child, or null for a declared
    // element — registry bookkeeping only: how the sync core knows a subtree
    // belongs to a Route's delegate (§9.18a).
    WuiSlot* slotOf(WuiElement* child) const { return m_childSlot.value(child); }

    // Does the document handle this signal? A QML `onClicked:` handler is a
    // declarative connection, which isSignalConnected() counts — and it is
    // protected, hence this forwarder. It drives both the browser's listener
    // set (§9.5a rule 1: no handler, no listener, no traffic) and the inbound
    // whitelist (§9.9b rule 2: a forged event for an unhandled signal is
    // refused).
    bool hasHandler(const QMetaMethod& signal) const { return isSignalConnected(signal); }

    // While watched (the sync core has it in the tree), a handler that comes or
    // goes is announced: the browser listens only for what is handled.
    void setWatched(bool on) { m_watched = on; }

    bool isComplete() const { return m_complete; }

    // `text` with the HTML specials escaped, for building `html` from data:
    // `html: "<b>" + escapeHtml(name) + "</b>"`.
    Q_INVOKABLE QString escapeHtml(const QString& text) const { return text.toHtmlEscaped(); }

    // Move the browser's keyboard focus here — an imperative DOM call the
    // tree cannot express (plans/020-wui.md §9.8a names it hook territory; this
    // one is common enough to be built in). Not yet in the browser (just
    // created, or the connection has not started): it is sent right after the
    // element's insertion.
    Q_INVOKABLE void focus();
    bool takeFocusRequest() { const bool f = m_focusRequested; m_focusRequested = false; return f; }

    // Open/close this dialog modally (§9.15a) — imperative DOM calls beside
    // focus(), and dialog-only: modality is a per-viewer action, never
    // document state (no `open` property; the patcher guards the tag again).
    // Same hold rule as focus(): sent right after the element's insertion
    // when the browser does not have it yet.
    Q_INVOKABLE void showModal();
    Q_INVOKABLE void close();
    // -1 none, 1 show, 0 close
    int takeModalRequest() { const int m = m_modalRequested; m_modalRequested = -1; return m; }

    // Send `name` + `data` to this element's client hook — its
    // received(name, data) runs in every browser showing the page (§9.8a).
    // An event, not state: nobody watching, nobody gets it; a page that
    // needs the browser to KNOW something puts it in a property (attrs) the
    // hook reads in mounted()/updated() — that includes anything pushed while
    // the document was being built. Made by an element created on a live
    // page (a new delegate's Component.onCompleted), it is sent right after
    // the element's insertion (of more than 100 that wait for it, the later ones
    // are dropped, as in the browser). `viewer` (a Page.actingViewer() token, 0 =
    // everyone) sends it to that one browser only — the capability elements'
    // reply-to-the-clicker routing (§9.12a rule 14); dropped when that viewer
    // has left or its view does not hold the element.
    Q_INVOKABLE void push(const QString& name, const QVariant& data = QVariant(), int viewer = 0);
    // The Page this element belongs to, or null while it is not in one — what
    // a framework component reads `viewers` / `broadcast` from (the capability
    // elements, plans/020-wui.md §9.12a). Walks the element tree at call time; a
    // Repeater delegate is in it only once its slot placed it.
    Q_INVOKABLE QObject* findPage() const;
    struct Push { QString name; QVariant data; int viewer = 0; };
    QList<Push> takePushes() { return std::exchange(m_pushes, {}); }
    bool hasPushes() const { return !m_pushes.isEmpty(); }
    QString hookName() const { return m_hook; }

    void classBegin() override {}
    void componentComplete() override;

signals:
    void tagChanged();
    void textChanged();
    void htmlChanged();
    void classesChanged();
    void visibleChanged();
    void titleChanged();
    void tabIndexChanged();
    void cssChanged();
    void attrsChanged();
    void hookChanged();
    void stylesChanged();
    void scriptsChanged();

    // band-1 events (§9.5a) — Qt past tense (§9.10a)
    void clicked();
    void doubleClicked();
    void keyPressed(const QString& key, int modifiers);
    void focused();
    void blurred();

    // The child list changed after creation (the sync core diffs it).
    void childElementsChanged();
    // Connections were made or cut, to any signal (while watched).
    void handlersChanged();

protected:
    void connectNotify(const QMetaMethod&) override { announceHandlers(); }
    void disconnectNotify(const QMetaMethod&) override { announceHandlers(); }
    bool event(QEvent* e) override;

private:
    static void appendData(QQmlListProperty<QObject>* list, QObject* obj);
    static qsizetype dataCount(QQmlListProperty<QObject>* list);
    static QObject* dataAt(QQmlListProperty<QObject>* list, qsizetype i);
    void childGone(QObject* child);
    friend class WuiSlot;
    friend class WuiRepeater;
    friend class WuiRoute;
    void rebuildChildren();       // re-expand m_slots; emits childElementsChanged
    void dropSlot(WuiSlot* s);
    void requestModal(bool show); // showModal()/close() common walk-to-Page
    void announceHandlers();

    QString m_tag;
    QString m_text;
    QString m_html;
    QStringList m_classes;
    bool m_visible = true;
    QString m_title;
    QVariant m_tabIndex;
    QVariantMap m_css;
    QStringList m_styles;
    QStringList m_scripts;
    QVariantMap m_attrs;
    QString m_hook;

    QList<QObject*> m_slots;           // declared elements + slots (Repeater, Route), in order
    QList<WuiElement*> m_children;     // m_slots expanded
    QHash<WuiElement*, WuiSlot*> m_childSlot;   // expanded child -> the slot it came from (§9.18a)
    QList<QObject*> m_resources;
    WuiElement* m_parentElement = nullptr;
    bool m_complete = false;
    bool m_watched = false;
    bool m_announcing = false;
    bool m_focusRequested = false;
    int m_modalRequested = -1;
    bool m_modalWarned = false;         // one tag-mismatch warning per element
    QList<Push> m_pushes;
    bool m_pushWarned = false;
};

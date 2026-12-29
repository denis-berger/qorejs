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

// One HTML element, server side: the state that WuiSync mirrors into the browser. Registered as
// `Element`, for a tag that has no type (`Element { tag: "dialog" }`), and the base of every
// generated element file (codegen.js).
//
// Children route like those of TuiItem (quirk #27): an Element joins the visual tree, anything else
// (Timer, Connections) is a resource. A Repeater or Route is a SLOT: its delegates take its place
// among the children, in declaration order (`Ul { Li {}  Repeater {}  Li {} }`).
class WuiPage;
class WuiSlot;

class WuiElement : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(Element)

    Q_PROPERTY(QString tag MEMBER m_tag NOTIFY tagChanged)
    // The global attributes, "base" in wui-schema.json.
    Q_PROPERTY(QString text MEMBER m_text NOTIFY textChanged)
    Q_PROPERTY(QString html MEMBER m_html NOTIFY htmlChanged)
    Q_PROPERTY(QStringList classes MEMBER m_classes NOTIFY classesChanged)
    Q_PROPERTY(bool visible MEMBER m_visible NOTIFY visibleChanged)
    Q_PROPERTY(QString title MEMBER m_title NOTIFY titleChanged)
    Q_PROPERTY(QVariant tabIndex MEMBER m_tabIndex NOTIFY tabIndexChanged)
    Q_PROPERTY(QVariantMap css MEMBER m_css NOTIFY cssChanged)
    Q_PROPERTY(QVariantMap attrs MEMBER m_attrs NOTIFY attrsChanged)
    // The name of a client hook, registered with Wui.hook() in one of the page's scripts.
    Q_PROPERTY(QString hook MEMBER m_hook NOTIFY hookChanged)
    // Stylesheets this element needs (URLs, relative to the app root): in <head> while a live element
    // names them, and before Page.stylesheets, so that the app's own rules win. A component brings
    // its CSS that way, from the `web/` folder of its module: `styles: ["_qore/mod/CliWeb/cli.css"]`.
    Q_PROPERTY(QStringList styles MEMBER m_styles NOTIFY stylesChanged)
    // Client scripts this element needs, named like `styles`. Each is loaded once and never dropped:
    // a script cannot be unloaded.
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
    // The children, with every slot expanded to its current delegates.
    const QList<WuiElement*>& childElements() const { return m_children; }
    WuiElement* parentElement() const { return m_parentElement; }
    // The slot (Repeater, Route) that made this child, or null for a declared one.
    WuiSlot* slotOf(WuiElement* child) const { return m_childSlot.value(child); }

    // Does the document handle this signal? isSignalConnected() counts a QML `onClicked:`, but it is
    // protected. Decides what the browser listens for, and which events are accepted from it.
    bool hasHandler(const QMetaMethod& signal) const { return isSignalConnected(signal); }

    // While watched (the sync core has it in the tree), a handler that comes or goes is announced.
    void setWatched(bool on) { m_watched = on; }

    bool isComplete() const { return m_complete; }

    // `text` with the HTML specials escaped, for building `html` from data:
    // `html: "<b>" + escapeHtml(name) + "</b>"`.
    Q_INVOKABLE QString escapeHtml(const QString& text) const { return text.toHtmlEscaped(); }

    // Moves the browser's keyboard focus here. An element that is not in the browser yet gets it
    // right after its insertion.
    Q_INVOKABLE void focus();
    bool takeFocusRequest() { const bool f = m_focusRequested; m_focusRequested = false; return f; }

    // Opens/closes this dialog modally: a viewer's action and never document state, hence no `open`
    // property. Held like focus() while the browser does not have the element.
    Q_INVOKABLE void showModal();
    Q_INVOKABLE void close();
    // -1 none, 1 show, 0 close
    int takeModalRequest() { const int m = m_modalRequested; m_modalRequested = -1; return m; }

    // Runs received(name, data) of this element's client hook, in every browser showing the page or
    // only in that of `viewer` (a Page.actingViewer() token; dropped when that viewer has left or does
    // not have the element). An event, not state: nobody watching, nobody gets it, and that includes
    // what is pushed while the document is being built. What the browser has to KNOW goes into a
    // property. Pushed by an element created on a live page, it is sent right after the insertion (of
    // more than 100 that wait for it, the later ones are dropped, as in the browser).
    Q_INVOKABLE void push(const QString& name, const QVariant& data = QVariant(), int viewer = 0);
    // The Page this element belongs to, or null. Walks the tree at call time: a Repeater delegate is
    // in it only once its slot has placed it.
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

    // The base events, in Qt's past tense.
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
    void requestModal(bool show);
    WuiPage* page() const;        // findPage()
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
    QHash<WuiElement*, WuiSlot*> m_childSlot;   // expanded child -> the slot it came from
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

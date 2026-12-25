#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMetaMethod>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include "wui-route.h"

class QTimer;
class WuiElement;
class WuiPage;

// The tree-sync core (plans/020-wui.md §8 step 2, §11.2): lives INSIDE the
// document's engine, owned by its Page, and speaks JSON text frames over
// duck-typed channels (see WuiPage). Vocabulary-neutral in its frames — ids,
// ins/rm/mv/prop down, ev/set up — while the vocabulary itself comes from
// wui-schema.json.
//
// Down:  {t:"schema",schema}  {t:"env",route?,media?}  {t:"reset"}  {t:"ready"}
//        {t:"ins",id,parent,index,tag,props,listen[,epochs]}  {t:"rm",id}
//        {t:"mv",id,parent,index}  {t:"prop",id,name,value[,epoch]}
//        {t:"focus",id}  {t:"modal",id,show}  {t:"push",id,name,data}
//        {t:"nav",href,replace}  {t:"back"}
// `mv` is "take it out, then insert it at `index` of `parent`" — same parent
// for a reorder (the keyed Repeater, §6.5.7).
// Up:    {t:"ev",id,name,args}   {t:"set",id,name,value,epoch}   {t:"hook",id,name,data}
//        {t:"env",loc,bp}  {t:"loc",href}  {t:"bp",index}
//
// The registry (node ids, the values the browser has, the §9.1a epochs) is the
// DOCUMENT's and outlives every connection: a channel is a PEER that is dumped
// the registry on arrival and fanned out every change after. That one shape
// serves the per-connection default (one peer at a time; a reconnect within the
// grace period re-attaches and gets a full re-dump with the same ids and
// epochs, so the browser can put back a half-typed draft — §9.13a) and
// broadcast (N peers on one document, §9.6a). While no peer is attached the
// registry keeps tracking, so a server write during an outage still bumps its
// epoch and wins over the recovered draft.
//
// §9.18a: under a `perViewer` Router on a broadcast page, the registry stays
// the document's — but each peer's stream is a PROJECTION. Every peer keeps
// its own location; the routes live on the UNION of the locations (a route is
// instantiated while ANY viewer, or the document, is on it); and ins/rm/mv/
// prop/focus/modal/push for a route's subtree reach only the peers whose
// location matches that route. `nav` is never rebroadcast, and a newcomer's
// env location picks its own view instead of following the document's.
//
// `env` is a per-peer handshake before the dump, only when the page has a
// Router or a Viewport: the browser's location and breakpoint apply BEFORE the
// first dump, so the first paint is already the right route and layout.
//
// Three §9.1a mechanisms: a client write is applied with the echo to THAT
// peer suppressed (provenance — every other peer gets it); every
// server-originated change to an input-owned property bumps a per-property
// epoch and crosses even into a focused input (server wins), and a client write
// carrying an older epoch is dropped; discrete input events carry the value as
// a signal argument.
//
// Inbound is hostile by default (§9.9b), per peer: node must exist (1), the
// event must be a schema event the document HANDLES (2), the node and its
// ancestors must be visible and the node not disabled (3), a write must target
// an input-owned property (4), payloads are type-checked and capped (5), and a
// flood or repeated violations close that peer's connection (6). A client
// hook's `emit` (§9.8a, rule 7) rides the same checks: a hooked node, a signal
// the document declared on that element itself (never a schema event, a
// property NOTIFY or a C++ signal) that it handles, at most one `var` argument.
class WuiSync : public QObject {
    Q_OBJECT
public:
    explicit WuiSync(WuiPage* page);
    ~WuiSync() override;

    void start();                          // build the registry, serve waiting peers
    void attach(QObject* channel);         // a new peer
    int viewers() const;                   // peers past the dump
    int actingViewer() const;              // the acting peer's serial, 0 outside a handler
    bool hasViewer(int serial) const;      // a live peer with that serial
    void deliverFocus(WuiElement* el);     // WuiElement::focus()
    void deliverPushes(WuiElement* el);    // WuiElement::push()
    void deliverModal(WuiElement* el, bool show);   // WuiElement::showModal()/close()
    void navigated(const QString& href, bool replace);   // Router.navigate()/replace()
    void back();                           // Router.back()
    void mediaChanged();                   // Viewport.breakpoints reassigned
    // Server-side first paint (plans/020-wui.md §9.13b): the registry as HTML with
    // `data-wid` stamps, plus what the browser needs to hydrate it — the dump
    // it would have been sent (the schema and the `ins` frames). Starts the
    // registry when the first dump has not run yet. Changes nothing: a peer
    // that attaches later is dumped as usual, and the browser adopts.
    // `renderLoc` (§9.18a): under a perViewer broadcast router, render the
    // projection that location would see — its routes join the union for the
    // render, and are restored after.
    QVariantMap render(const QString& renderLoc = QString());

    struct PropSpec {
        QString type;          // string bool int real enum list map var
        bool owned = false;
        QStringList values;    // enum value names, index == QML enum value
        QVariant def;          // default (omitted from ins when equal)
        QString route;         // how the browser applies it (wui-schema.json)
        QString attrName;      // route "attr": the attribute, when not lowercase(name)
    };
    struct EventSpec {
        QStringList argTypes;
    };
    struct TagSpec {
        QHash<QString, PropSpec> props;    // base + element
        QHash<QString, EventSpec> events;
        QStringList propOrder;
    };

signals:
    void peerClosed();       // a peer went away, for any reason
    void peerRefused();      // … because of repeated violations (rule 6)
    void viewersChanged();

private slots:
    void onNotify();
    void onChildrenChanged();
    void onNodeDestroyed(QObject* obj);
    void onMessage(const QString& text);
    void onChannelClosed();
    void onChannelDestroyed(QObject* obj);

private:
    struct Node {
        int id = 0;
        int parent = 0;
        WuiElement* el = nullptr;
        const TagSpec* spec = nullptr;
        QPointer<WuiRoute> route;              // §9.18a: the route whose delegate subtree this is
        QVector<int> children;                 // the browser's order
        QHash<int, QStringList> propsBySignal; // NOTIFY index -> props
        QHash<QString, int> epoch;             // input-owned props only
        QHash<QString, QJsonValue> sent;       // what the browsers have, per prop
    };
    struct Peer {
        QObject* key = nullptr;                // the channel, also after it dies
        int serial = 0;                        // Page.actingViewer() token, never reused
        QPointer<QObject> ch;
        QMetaMethod send;
        int sendArg = 0;                       // 0 QString, 1 QJSValue, 2 QVariant
        bool live = false;                     // dumped; receives the fan-out
        QString loc;                           // §9.18a: this viewer's path
        QSet<int> nodes;                       // §9.18a: the ids this peer has
        QTimer* envTimer = nullptr;            // waiting for the env reply
        QElapsedTimer clock;                   // §9.9b rule 6
        double tokens = 0;
        int violations = 0;
    };

    Peer* peerOf(QObject* ch) const;
    void sendTo(Peer* p, const QJsonObject& frame);
    void broadcast(const QJsonObject& frame, Peer* except = nullptr);
    bool anyLive() const;
    void dump(Peer* p);
    void sendSubtree(Peer* p, Node* n, int index);
    void dropPeer(Peer* p, bool refused);
    void closePeer(Peer* p, int code, const QString& reason);
    // --- §9.18a per-viewer projection ---
    bool perViewer() const;                    // perViewer router on a broadcast page
    bool visibleAt(const Node* n, const QString& loc) const;    // loc holds the node's route ("" = all)
    bool visibleTo(const Peer* p, const Node* n) const;   // the peer's location holds the node's route
    bool anyHolder(const Node* n) const;       // a live peer whose view has the node
    void sendHolders(Node* n, const QJsonObject& frame, Peer* except = nullptr);
    int peerIndex(const Peer* p, Node* parent, int child) const;  // index among the peer's held siblings
    void refreshLocations();                   // the union follows the peers' locations
    void syncPeerView(Peer* p);                // diff the peer's stream to its view
    void dropFromPeers(int id);                // a subtree's ids leave every peer's view set

    Node* registerSubtree(WuiElement* el, int parent, int index);
    void unregisterSubtree(int id);
    QJsonObject insFrame(Node* n, int index) const;
    void dumpFrames(Node* n, int index, QJsonArray& out) const;
    void renderNode(Node* n, QString& out) const;
    QString renderAttrs(Node* n, bool root) const;
    QJsonObject propsOf(Node* n, bool omitDefaults) const;
    QJsonValue wireValue(Node* n, const QString& prop) const;
    QStringList listenedEvents(Node* n) const;
    bool interactive(Node* n) const;
    void flushFocus();
    void setPendingModal(WuiElement* el, bool show);
    void flushModal();
    void flushPushes();
    bool isHookSignal(Node* n, const QMetaMethod& sig) const;

    bool violation(Peer* p, const QString& why);   // true when the peer was closed
    void handleEvent(Peer* p, Node* n, const QJsonObject& f);
    void handleSet(Peer* p, Node* n, const QJsonObject& f);
    void handleHook(Peer* p, Node* n, const QJsonObject& f);
    void handleEnv(Peer* p, const QJsonObject& f);
    bool applyLocation(Peer* p, const QJsonValue& href);
    bool applyBreakpoint(Peer* p, const QJsonValue& index);

    WuiPage* m_page;
    bool m_started = false;
    QList<QPointer<QObject>> m_waiting;    // attached before start()
    QList<Peer*> m_peers;
    int m_nextSerial = 1;

    QHash<int, Node*> m_byId;
    QHash<QObject*, Node*> m_byObj;
    int m_nextId = 1;

    // provenance: the (peer, node, prop) a client write is being applied to
    Peer* m_applyingPeer = nullptr;
    Node* m_applyingNode = nullptr;
    QString m_applyingProp;
    Peer* m_actingPeer = nullptr;          // whose event is being handled
    QPointer<WuiElement> m_pendingFocus;
    QPointer<WuiElement> m_pendingModal;   // + m_pendingModalShow (§9.15a)
    bool m_pendingModalShow = false;
    QList<QPointer<WuiElement>> m_pushers; // elements with push()es not yet sent
    QString m_renderLoc;                   // §9.18a: render()'s projected location
    bool m_warnedSharedViewport = false;
};

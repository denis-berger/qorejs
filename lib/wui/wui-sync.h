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
#include "wui-router.h"

class QTimer;
class WuiElement;
class WuiPage;

// The tree-sync core: lives INSIDE the document's engine, owned by its Page, and speaks JSON text
// frames (docs/wui/spec.md §2) over duck-typed channels (see WuiPage). The vocabulary comes from
// wui-schema.json.
//
// The registry (node ids, the values the browser has, the epochs) is the DOCUMENT's and outlives
// every connection. A channel is a PEER: it is dumped the registry on arrival and gets every change
// after that. So one shape serves a reconnect (same ids and epochs: the browser can put back a
// half-typed draft) and a broadcast document with many peers. With no peer attached it goes on
// tracking: a server write during an outage still bumps its epoch and wins over the draft.
//
// Under a `perViewer` Router on a broadcast page each peer's stream is a PROJECTION: every peer has
// a location of its own, a route exists while ANY viewer or the document is on it, and the frames
// for what is in a route reach only the peers whose location matches it.
//
// Input-owned properties: a client write is not echoed to its writer, unless the document corrected
// the value. Every change by the server bumps the property's epoch and crosses even into a focused
// input; a client write with an older epoch is dropped.
//
// Inbound is hostile by default, per peer:
//   1  the node exists, and this peer has it
//   2  the event is one of the schema that the document HANDLES
//   3  the node and its ancestors are visible, and it is not disabled
//   4  a write goes to an input-owned property
//   5  the payload has the declared types, is not too long, and the control could hold it
//   6  a flood or repeated violations close that peer's connection
//   7  a hook's emit: on a node with a hook, a signal the document declared on that element itself
//      and handles, with at most one `var` argument
// What an honest browser can send when it races a change of the document (a click on a row just
// removed) is dropped without being counted.
class WuiSync : public QObject {
    Q_OBJECT
public:
    explicit WuiSync(WuiPage* page);
    ~WuiSync() override;

    void start();                          // build the registry, serve waiting peers
    void attach(QObject* channel);         // a new peer
    int viewers() const;                   // peers past the dump
    int actingViewer() const;              // the acting peer's serial, 0 outside a handler
    bool hasViewer(int serial, QObject* el) const;   // a live peer with that serial that has `el`
    int viewersOf(QObject* el) const;      // live peers that have the element
    void deliverFocus(WuiElement* el);     // WuiElement::focus()
    void deliverPushes(WuiElement* el);    // WuiElement::push()
    void deliverModal(WuiElement* el, bool show);   // WuiElement::showModal()/close()
    void navigated(const WuiRouter::Location& to, bool replace);   // Router.navigate()/replace()
    void back();                           // Router.back()
    void mediaChanged();                   // Viewport.breakpoints reassigned
    // Server-side first paint: the registry as HTML with `data-wid` stamps, plus the dump the browser
    // hydrates it from (the schema and the `ins` frames). Starts the registry when the first dump
    // has not run yet. Changes nothing: a peer that attaches later is dumped as usual.
    // `path`: under a perViewer broadcast router, the projection that location would see. Its route
    // stays for some seconds after, so the browser that connects finds the nodes it was sent.
    QVariantMap render(const QString& path = QString());

    struct PropSpec {
        QString type;          // string bool int real enum list map var
        bool owned = false;
        QStringList values;    // enum value names, index == QML enum value
        QVariant def;          // default (omitted from ins when equal)
        QString route;         // how the browser applies it (wui-schema.json)
        QString attrName;      // route "attr": the attribute, when not lowercase(name)
    };
    struct EventSpec {
        QStringList argNames;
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
    void onTagChanged();
    void onHandlersChanged();
    void onMessage(const QString& text);
    void onChannelClosed();
    void onChannelDestroyed(QObject* obj);

private:
    struct Node {
        int id = 0;
        int parent = 0;
        WuiElement* el = nullptr;
        const TagSpec* spec = nullptr;
        QPointer<WuiRoute> route;              // the route whose delegate subtree this is
        QVector<int> children;                 // the browser's order
        QHash<int, QStringList> propsBySignal; // NOTIFY index -> props
        QHash<QString, int> epoch;             // input-owned props only
        QHash<QString, QJsonValue> sent;       // what the browsers have, per prop
        QStringList listen;                    // … and the events they listen for
    };
    struct Peer {
        QObject* key = nullptr;                // the channel, also after it dies
        int serial = 0;                        // Page.actingViewer() token, never reused
        QPointer<QObject> ch;
        QMetaMethod send;
        int sendArg = 0;                       // 0 QString, 1 QJSValue, 2 QVariant
        bool live = false;                     // dumped; receives the fan-out
        bool gone = false;                     // its channel closed inside a send()
        WuiRouter::Location loc;               // where this viewer is
        QSet<int> nodes;                       // the ids this peer has
        QSet<int> left;                        // … and had before its last move
        QTimer* envTimer = nullptr;            // waiting for the env reply
        QElapsedTimer clock;                   // rule 6: when the tokens were last refilled
        double tokens = 0;
        int violations = 0;
        bool warnedSize = false;
    };

    Peer* peerOf(QObject* ch) const;
    void sendTo(Peer* p, const QJsonObject& frame);
    void sendText(Peer* p, const QString& text);
    void channelGone(QObject* ch);
    void broadcast(const QJsonObject& frame, Peer* except = nullptr);
    bool anyLive() const;
    void dump(Peer* p);
    void sendSubtree(Peer* p, Node* n, int index);
    void dropPeer(Peer* p, bool refused);
    void closePeer(Peer* p, int code, const QString& reason);
    // --- per-viewer projection ---
    bool perViewer() const;                    // perViewer router on a broadcast page
    QString viewOf(const Peer* p) const;       // the path that picks its routes, "" = all
    // A view at `path` that has `parent` has `child`: only a route's delegate
    // root is picked by the path, everything below follows it.
    static bool viewHas(const QString& path, const Node* parent, const Node* child);
    static bool holds(const Peer* p, const Node* n) { return p->live && p->nodes.contains(n->id); }
    bool anyHolder(const Node* n) const;
    void sendHolders(const Node* n, const QJsonObject& frame, const Peer* except = nullptr);
    void sendActing(const Node* n, const QJsonObject& frame);   // to the acting peer, else every holder
    void refreshLocations();                   // the union follows the peers' locations
    void syncPeerView(Peer* p);                // diff the peer's stream to its view
    void dropFromPeers(int id);                // a subtree's ids leave every peer's view set

    Node* registerSubtree(WuiElement* el, int parent, int index);
    void unregisterSubtree(int id);
    void removeNode(Node* n);                  // … and out of every browser
    void diffChildren(Node* n);
    void refreshListen(Node* n);
    QJsonObject insFrame(Node* n, int index) const;
    void dumpFrames(Node* n, int index, QJsonArray& out) const;
    void renderNode(Node* n, QString& out) const;
    QString renderAttrs(Node* n, bool root) const;
    QJsonObject propsOf(Node* n, bool omitDefaults) const;
    QJsonValue wireValue(Node* n, const QString& prop) const;
    QStringList listenedEvents(Node* n) const;
    bool interactive(Node* n) const;
    bool offers(Node* n, const QString& prop, const QVariant& v) const;
    bool selectOffers(Node* n, const QString& value) const;
    void settle(Node* n, const QString& prop);  // a server write of the value it has
    void flushFocus();
    void setPendingModal(WuiElement* el, bool show);
    void flushModal();
    void flushPushes();
    bool isHookSignal(Node* n, const QMetaMethod& sig) const;

    bool violation(Peer* p, const QString& why);   // true when the peer was closed
    void handleEvent(Peer* p, Node* n, const QJsonObject& f);
    void handleSet(Peer* p, Node* n, const QJsonObject& f);
    void handleHook(Peer* p, Node* n, const QJsonObject& f);
    void handleOversized(Peer* p, const QString& text);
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

    // provenance: the (node, prop) a client write is being applied to
    Node* m_applyingNode = nullptr;
    QString m_applyingProp;
    Peer* m_actingPeer = nullptr;          // whose event is being handled
    QPointer<WuiElement> m_pendingFocus;
    QPointer<WuiElement> m_pendingModal;   // + m_pendingModalShow
    bool m_pendingModalShow = false;
    QList<QPointer<WuiElement>> m_pushers; // elements with push()es not yet sent
    QString m_renderPath;                  // render()'s projected location
    struct Held { int id; QString path; };
    QList<Held> m_held;                    // routes kept for a browser about to connect
    int m_nextHeld = 1;
    int m_sending = 0;
    bool m_warnedSharedViewport = false;
};

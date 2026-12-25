#include "wui-sync.h"
#include "wui-element.h"
#include "wui-html.h"
#include "wui-page.h"
#include "wui-router.h"
#include "wui-route.h"
#include "wui-slot.h"
#include "wui-viewport.h"

#include <QFile>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMetaProperty>
#include <QTimer>
#include <QtDebug>

#include <functional>

namespace {

constexpr int kMaxString = 64 * 1024;     // §9.9b rule 5: a form field, not a file upload
constexpr double kRatePerSec = 100;       // §9.9b rule 6: sustained inbound frames/s
constexpr double kRateBurst = 200;
constexpr int kMaxViolations = 20;
constexpr int kMaxHref = 2048;            // a location the browser reports
constexpr int kEnvTimeoutMs = 2000;       // a peer that never answers `env` gets defaults

// ------------------------------------------------------------------ schema --

struct Schema {
    QJsonObject wire;                              // sent to the browser
    QHash<QString, WuiSync::TagSpec> byTag;
    WuiSync::TagSpec base;                         // unknown tag (Element escape hatch)
};

void addProps(WuiSync::TagSpec& t, const QJsonObject& props)
{
    for (auto it = props.begin(); it != props.end(); ++it) {
        const QJsonObject p = it.value().toObject();
        WuiSync::PropSpec s;
        s.type = p.value("type").toString();
        s.owned = p.value("owned").toBool();
        s.route = p.value("route").toString();
        s.attrName = p.value("attrName").toString();
        for (const QJsonValue& v : p.value("values").toArray())
            s.values << v.toString();
        if (p.contains("default"))
            s.def = p.value("default").toVariant();
        if (!t.props.contains(it.key()))
            t.propOrder << it.key();
        t.props.insert(it.key(), s);
    }
}

void addEvents(WuiSync::TagSpec& t, const QJsonObject& events)
{
    for (auto it = events.begin(); it != events.end(); ++it) {
        WuiSync::EventSpec e;
        for (const QJsonValue& a : it.value().toObject().value("args").toArray())
            e.argTypes << a.toArray().at(1).toString();
        t.events.insert(it.key(), e);
    }
}

// `_doc` keys are authoring notes — wherever they sit, they never belong in
// the schema frame or the SSR state blob.
static void stripDocs(QJsonObject& o)
{
    for (auto it = o.begin(); it != o.end();) {
        if (it.key() == QLatin1String("_doc")) {
            it = o.erase(it);
            continue;
        }
        QJsonObject child = it.value().toObject();
        if (!child.isEmpty()) {
            stripDocs(child);
            it.value() = child;
        }
        ++it;
    }
}

const Schema& schema()
{
    static const Schema s = [] {
        Schema out;
        // qt_add_qml_module RESOURCES land under the module's resource prefix,
        // which depends on the QTP0001 policy — try both.
        for (const char* path : {":/qt/qml/Wui/wui-schema.json", ":/Wui/wui-schema.json"}) {
            QFile f(QString::fromLatin1(path));
            if (f.open(QIODevice::ReadOnly)) {
                out.wire = QJsonDocument::fromJson(f.readAll()).object();
                break;
            }
        }
        if (out.wire.isEmpty())
            qWarning("Wui: wui-schema.json missing from the plugin resources");
        stripDocs(out.wire);
        const QJsonObject base = out.wire.value("base").toObject();
        addProps(out.base, base.value("props").toObject());
        addEvents(out.base, base.value("events").toObject());

        WuiSync::TagSpec page = out.base;
        addProps(page, out.wire.value("page").toObject().value("props").toObject());
        out.byTag.insert("page", page);

        const QJsonObject els = out.wire.value("elements").toObject();
        for (auto it = els.begin(); it != els.end(); ++it) {
            const QJsonObject e = it.value().toObject();
            WuiSync::TagSpec t = out.base;
            addProps(t, e.value("props").toObject());
            addEvents(t, e.value("events").toObject());
            out.byTag.insert(e.value("tag").toString(), t);
        }
        return out;
    }();
    return s;
}

const WuiSync::TagSpec* specFor(const QString& tag)
{
    const Schema& s = schema();
    auto it = s.byTag.constFind(tag);
    return it != s.byTag.constEnd() ? &it.value() : &s.base;
}

QVariant plain(QVariant v)
{
    if (v.metaType() == QMetaType::fromType<QJSValue>())
        return v.value<QJSValue>().toVariant();
    return v;
}

QMetaMethod findSignal(const QObject* obj, const QString& name)
{
    const QMetaObject* mo = obj->metaObject();
    const QByteArray n = name.toUtf8();
    for (int i = mo->methodCount() - 1; i >= 0; --i) {
        const QMetaMethod m = mo->method(i);
        if (m.methodType() == QMetaMethod::Signal && m.name() == n)
            return m;
    }
    return {};
}

// A wire value against a schema type. Returns false when it does not fit
// (rule 5) — never coerces a wrong-typed payload into shape.
bool fromWire(const QJsonValue& v, const QString& type, QVariant* out)
{
    if (type == "string") {
        if (!v.isString() || v.toString().size() > kMaxString) return false;
        *out = v.toString();
    } else if (type == "bool") {
        if (!v.isBool()) return false;
        *out = v.toBool();
    } else if (type == "int") {
        if (!v.isDouble()) return false;
        const double d = v.toDouble();
        if (d != double(qint64(d)) || d < INT_MIN || d > INT_MAX) return false;
        *out = int(d);
    } else if (type == "real") {
        if (!v.isDouble()) return false;
        *out = v.toDouble();
    } else {
        return false;          // owned props / event args are scalar by design
    }
    return true;
}

} // namespace

// -----------------------------------------------------------------------------

WuiSync::WuiSync(WuiPage* page) : QObject(nullptr), m_page(page) {}

WuiSync::~WuiSync()
{
    for (Peer* p : std::as_const(m_peers)) {
        if (p->ch)
            disconnect(p->ch, nullptr, this, nullptr);
        delete p->envTimer;
        delete p;
    }
    qDeleteAll(m_byId);
}

void WuiSync::start()
{
    if (m_started)
        return;
    m_started = true;
    registerSubtree(m_page, 0, 0);
    flushPushes();       // made while the document was built: nobody was watching
    const auto waiting = m_waiting;
    m_waiting.clear();
    for (const QPointer<QObject>& ch : waiting)
        if (ch)
            attach(ch);
}

int WuiSync::viewers() const
{
    int n = 0;
    for (Peer* p : m_peers)
        n += p->live ? 1 : 0;
    return n;
}

int WuiSync::actingViewer() const
{
    return m_actingPeer && m_actingPeer->live ? m_actingPeer->serial : 0;
}

bool WuiSync::hasViewer(int serial) const
{
    for (Peer* p : m_peers)
        if (p->serial == serial && p->live)
            return true;
    return false;
}

bool WuiSync::anyLive() const
{
    for (Peer* p : m_peers)
        if (p->live)
            return true;
    return false;
}

WuiSync::Peer* WuiSync::peerOf(QObject* ch) const
{
    for (Peer* p : m_peers)
        if (p->key == ch)
            return p;
    return nullptr;
}

// ------------------------------------------------------------------- peers --

void WuiSync::attach(QObject* channel)
{
    if (!channel || peerOf(channel))
        return;
    if (!m_started) {
        m_waiting.append(channel);
        return;
    }
    // One document, one browser — unless it is a broadcast document. A second
    // peer replaces the first (the host only re-attaches after the first is
    // gone; this is the backstop).
    if (!m_page->isBroadcast()) {
        for (Peer* old : QList<Peer*>(m_peers))
            closePeer(old, 4002, QStringLiteral("replaced by a newer connection"));
    }

    auto* p = new Peer;
    p->key = channel;
    p->serial = m_nextSerial++;
    p->ch = channel;
    p->clock.start();
    p->tokens = kRateBurst;
    const QMetaObject* mo = channel->metaObject();
    for (int i = 0; i < mo->methodCount(); ++i) {
        const QMetaMethod m = mo->method(i);
        if (m.name() == "send" && m.parameterCount() == 1
            && m.methodType() != QMetaMethod::Signal) {
            // The server-side WebSocket wrapper takes a QJSValue; a QML-declared
            // `function send(t)` (a test channel) takes a QVariant.
            const QMetaType pt = m.parameterMetaType(0);
            if (pt == QMetaType::fromType<QString>()) { p->send = m; p->sendArg = 0; }
            else if (pt == QMetaType::fromType<QJSValue>()) { p->send = m; p->sendArg = 1; }
            else if (pt == QMetaType::fromType<QVariant>()) { p->send = m; p->sendArg = 2; }
        }
        if (m.methodType() != QMetaMethod::Signal)
            continue;
        if (m.name() == "message" && m.parameterCount() == 1
            && m.parameterMetaType(0) == QMetaType::fromType<QString>()) {
            connect(channel, m, this,
                    metaObject()->method(metaObject()->indexOfSlot("onMessage(QString)")));
        } else if (m.name() == "closed") {
            connect(channel, m, this,
                    metaObject()->method(metaObject()->indexOfSlot("onChannelClosed()")));
        }
    }
    if (!p->send.isValid())
        qWarning("Wui: Page channel has no send(text) method — nothing will reach the browser");
    connect(channel, &QObject::destroyed, this, &WuiSync::onChannelDestroyed);
    m_peers.append(p);

    sendTo(p, {{"t", "schema"}, {"schema", schema().wire}});
    WuiRouter* router = m_page->router();
    WuiViewport* vp = m_page->viewport();
    if (!router && !vp) {
        dump(p);
        return;
    }
    // The env handshake: the browser's location and breakpoint, applied before
    // the first dump so its first paint is already right.
    QJsonObject env{{"t", "env"}};
    if (router)
        env.insert("route", router->mode() == WuiRouter::Path ? "path" : "hash");
    if (vp)
        env.insert("media", QJsonArray::fromStringList(vp->media()));
    sendTo(p, env);
    p->envTimer = new QTimer(this);
    p->envTimer->setSingleShot(true);
    connect(p->envTimer, &QTimer::timeout, this, [this, p] {
        if (m_peers.contains(p) && !p->live)
            dump(p);
    });
    p->envTimer->start(kEnvTimeoutMs);
}

void WuiSync::dump(Peer* p)
{
    if (p->envTimer) {
        p->envTimer->deleteLater();
        p->envTimer = nullptr;
    }
    p->nodes.clear();
    sendTo(p, {{"t", "reset"}});
    if (Node* root = m_byObj.value(m_page))
        sendSubtree(p, root, 0);
    sendTo(p, {{"t", "ready"}});
    p->live = true;
    emit viewersChanged();
    // A broadcast document's route is shared: the newcomer follows it — but
    // under perViewer (§9.18a) the newcomer's own env location picked its view
    // already, and no nav-replace may undo it.
    if (m_page->isBroadcast() && m_page->router() && !perViewer())
        sendTo(p, {{"t", "nav"}, {"href", m_page->router()->href()}, {"replace", true}});
    flushFocus();
    flushModal();
    flushPushes();
}

void WuiSync::sendSubtree(Peer* p, Node* n, int index)
{
    if (!visibleTo(p, n))
        return;      // §9.18a: another viewer's route — not this peer's stream
    sendTo(p, insFrame(n, index));
    p->nodes.insert(n->id);
    int held = 0;    // the peer's index counts only the siblings it holds
    for (int i = 0; i < n->children.size(); ++i) {
        if (Node* c = m_byId.value(n->children.at(i))) {
            if (visibleTo(p, c)) {
                sendSubtree(p, c, held);
                ++held;
            }
        }
    }
}

void WuiSync::sendTo(Peer* p, const QJsonObject& frame)
{
    if (!p->ch || !p->send.isValid())
        return;
    const QString text = QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact));
    if (p->sendArg == 1)
        p->send.invoke(p->ch, Qt::DirectConnection, Q_ARG(QJSValue, QJSValue(text)));
    else if (p->sendArg == 2)
        p->send.invoke(p->ch, Qt::DirectConnection, Q_ARG(QVariant, QVariant(text)));
    else
        p->send.invoke(p->ch, Qt::DirectConnection, Q_ARG(QString, text));
}

void WuiSync::broadcast(const QJsonObject& frame, Peer* except)
{
    for (Peer* p : QList<Peer*>(m_peers))
        if (p->live && p != except)
            sendTo(p, frame);
}

void WuiSync::onChannelClosed()
{
    if (Peer* p = peerOf(sender()))
        dropPeer(p, false);
}

void WuiSync::onChannelDestroyed(QObject* obj)
{
    // A socket wrapper may die without `closed` (the state seam's lesson).
    if (Peer* p = peerOf(obj))
        dropPeer(p, false);
}

void WuiSync::dropPeer(Peer* p, bool refused)
{
    if (!m_peers.removeOne(p))
        return;
    if (p->ch)
        disconnect(p->ch, nullptr, this, nullptr);
    if (m_applyingPeer == p) m_applyingPeer = nullptr;
    if (m_actingPeer == p) m_actingPeer = nullptr;
    const bool wasLive = p->live;
    delete p->envTimer;
    delete p;
    if (wasLive)
        emit viewersChanged();
    if (wasLive)
        refreshLocations();    // §9.18a: a route only this viewer had may drop
    if (refused)
        emit peerRefused();
    emit peerClosed();
}

void WuiSync::closePeer(Peer* p, int code, const QString& reason)
{
    // Close first, THEN tell the page: the host reacts to the drop by ending
    // the session, which must not beat this close code onto the wire. The
    // channel's own `closed` (possibly synchronous) is cut off beforehand.
    QPointer<QObject> ch = p->ch;
    if (ch) {
        disconnect(ch, nullptr, this, nullptr);
        const int ci = ch->metaObject()->indexOfMethod("close(int,QString)");
        if (ci >= 0)
            ch->metaObject()->method(ci).invoke(ch, Qt::DirectConnection,
                                                Q_ARG(int, code), Q_ARG(QString, reason));
    }
    dropPeer(p, code == 1008);
}

// ------------------------------------------- §9.18a per-viewer projection --

bool WuiSync::perViewer() const
{
    WuiRouter* r = m_page->router();
    return r && r->perViewerEffective();
}

// `loc` empty (no location known) sees the whole document, like today.
bool WuiSync::visibleAt(const Node* n, const QString& loc) const
{
    if (loc.isEmpty() || !n->route)
        return true;
    QVariantMap params;
    return m_page->router()->matchesLoc(n->route->path(), loc, &params);
}

bool WuiSync::visibleTo(const Peer* p, const Node* n) const
{
    return !perViewer() || visibleAt(n, p->loc);
}

bool WuiSync::anyHolder(const Node* n) const
{
    if (!perViewer() || !n->route)
        return anyLive();
    for (Peer* p : m_peers)
        if (p->live && visibleTo(p, n))
            return true;
    return false;
}

void WuiSync::sendHolders(Node* n, const QJsonObject& frame, Peer* except)
{
    if (!perViewer()) {
        broadcast(frame, except);
        return;
    }
    for (Peer* p : QList<Peer*>(m_peers))
        if (p->live && p != except && visibleTo(p, n))
            sendTo(p, frame);
}

int WuiSync::peerIndex(const Peer* p, Node* parent, int child) const
{
    int index = 0;
    for (int i = 0; i < child && i < parent->children.size(); ++i)
        if (Node* c = m_byId.value(parent->children.at(i)); c && visibleTo(p, c))
            ++index;
    return index;
}

// The union follows the peers: a route lives while any viewer — or the
// document — is on it. setPeerLocations emits locationsChanged only on a real
// change, which is what re-runs the routes' evaluate().
void WuiSync::refreshLocations()
{
    if (!perViewer())
        return;
    QStringList locs;
    for (Peer* p : m_peers)
        if (!p->loc.isEmpty())
            locs << p->loc;      // a peer mid-env-handshake counts too: its route must exist for its dump
    m_page->router()->setPeerLocations(locs);
}

// Bring ONE peer's stream to its view: `ins` for what its new location shows
// (parents first), `rm` for what its old one had. Every other peer's stream is
// untouched — that is the whole §9.18a projection.
void WuiSync::syncPeerView(Peer* p)
{
    if (!p->live || !perViewer())
        return;
    Node* root = m_byObj.value(m_page);
    if (!root)
        return;
    QSet<int> want;
    QList<Node*> entering;
    std::function<void(Node*)> walk = [&](Node* n) {
        want.insert(n->id);
        if (!p->nodes.contains(n->id))
            entering.append(n);
        for (int c : n->children)
            if (Node* cn = m_byId.value(c); cn && visibleTo(p, cn))
                walk(cn);
    };
    walk(root);
    for (int id : std::as_const(p->nodes))
        if (!want.contains(id))
            sendTo(p, {{"t", "rm"}, {"id", id}});
    p->nodes = want;
    for (Node* n : entering) {
        Node* parent = m_byId.value(n->parent);
        const int at = parent ? parent->children.indexOf(n->id) : 0;
        sendTo(p, insFrame(n, parent ? peerIndex(p, parent, at) : 0));
    }
}

void WuiSync::dropFromPeers(int id)
{
    if (Node* n = m_byId.value(id)) {
        for (Peer* p : m_peers)
            p->nodes.remove(id);
        for (int c : n->children)
            dropFromPeers(c);
    }
}

// ----------------------------------------------------------------- outbound --

QJsonValue WuiSync::wireValue(Node* n, const QString& prop) const
{
    const PropSpec& s = n->spec->props[prop];
    const QVariant v = plain(n->el->property(prop.toUtf8().constData()));
    if (s.type == "enum") {
        const int i = v.toInt();
        return (i >= 0 && i < s.values.size()) ? QJsonValue(s.values.at(i).toLower())
                                                 : QJsonValue(QString());
    }
    return QJsonValue::fromVariant(v);
}

QJsonObject WuiSync::propsOf(Node* n, bool omitDefaults) const
{
    QJsonObject out;
    for (const QString& name : n->spec->propOrder) {
        const PropSpec& s = n->spec->props[name];
        const QJsonValue v = n->sent.value(name);
        if (omitDefaults) {
            if (s.def.isValid()) {
                if (v == QJsonValue::fromVariant(s.def)) continue;
            } else if (s.type == "var") {
                // Unset is the only default: "" and 0 are values an HTML
                // attribute's absence does not mean (§9.17).
                if (v.isNull() || v.isUndefined()) continue;
            } else if (v.isNull() || v.isUndefined()
                       || (v.isString() && v.toString().isEmpty())
                       || (v.isBool() && !v.toBool())
                       || (v.isDouble() && v.toDouble() == 0 && s.type != "enum")
                       || (v.isArray() && v.toArray().isEmpty())
                       || (v.isObject() && v.toObject().isEmpty())
                       || (s.type == "enum" && v.toString() == s.values.value(0).toLower())) {
                continue;
            }
        }
        out.insert(name, v);
    }
    return out;
}

QStringList WuiSync::listenedEvents(Node* n) const
{
    QStringList out;
    for (auto it = n->spec->events.begin(); it != n->spec->events.end(); ++it) {
        const QMetaMethod sig = findSignal(n->el, it.key());
        if (sig.isValid() && n->el->hasHandler(sig))
            out << it.key();
    }
    out.sort();
    return out;
}

QJsonObject WuiSync::insFrame(Node* n, int index) const
{
    QJsonArray listen;
    for (const QString& e : listenedEvents(n)) listen.append(e);
    QJsonObject f{{"t", "ins"}, {"id", n->id}, {"parent", n->parent}, {"index", index},
                  {"tag", n->el->tag()}, {"props", propsOf(n, true)}, {"listen", listen}};
    // The epochs travel with the node, so a browser re-dumped after an outage
    // can tell its recovered draft from a server write it missed (§9.13a).
    QJsonObject epochs;
    for (auto it = n->epoch.begin(); it != n->epoch.end(); ++it)
        if (it.value() > 0)
            epochs.insert(it.key(), it.value());
    if (!epochs.isEmpty())
        f.insert("epochs", epochs);
    return f;
}

WuiSync::Node* WuiSync::registerSubtree(WuiElement* el, int parent, int index)
{
    auto* n = new Node;
    n->id = m_nextId++;
    n->parent = parent;
    n->el = el;
    n->spec = specFor(el->tag());
    // §9.18a: which route's delegate subtree this is. Inherited from the
    // parent node; only a delegate ROOT takes its route from the slot — and a
    // Route nested inside another route's delegate stays with the outer one
    // (the §9.18a escape: document-routed, not a projection of its own).
    if (Node* pn = m_byId.value(parent); pn && pn->route)
        n->route = pn->route;
    else if (WuiElement* pe = el->parentElement())
        n->route = qobject_cast<WuiRoute*>(pe->slotOf(el));
    m_byId.insert(n->id, n);
    m_byObj.insert(el, n);
    if (Node* p = m_byId.value(parent))
        p->children.insert(qMin(index, int(p->children.size())), n->id);

    // One relay for every mirrored property: the sender's signal index names
    // the property (several properties may share one NOTIFY).
    const QMetaObject* mo = el->metaObject();
    const QMetaMethod relay = metaObject()->method(metaObject()->indexOfSlot("onNotify()"));
    for (const QString& name : n->spec->propOrder) {
        const int pi = mo->indexOfProperty(name.toUtf8().constData());
        if (pi < 0) continue;
        const QMetaProperty mp = mo->property(pi);
        if (!mp.hasNotifySignal()) continue;
        const int si = mp.notifySignalIndex();
        if (!n->propsBySignal.contains(si))
            connect(el, mp.notifySignal(), this, relay);
        n->propsBySignal[si] << name;
        if (n->spec->props[name].owned)
            n->epoch.insert(name, 0);
    }
    for (const QString& name : n->spec->propOrder)
        n->sent.insert(name, wireValue(n, name));
    connect(el, &WuiElement::childElementsChanged, this, &WuiSync::onChildrenChanged);
    connect(el, &QObject::destroyed, this, &WuiSync::onNodeDestroyed);

    const QList<WuiElement*>& kids = el->childElements();
    for (int i = 0; i < kids.size(); ++i)
        registerSubtree(kids.at(i), n->id, i);
    // A focus()/showModal() made before the element was registered (a
    // delegate's Component.onCompleted, or before the first dump).
    if (el->takeFocusRequest())
        m_pendingFocus = el;
    if (el->tag() == QLatin1String("dialog")) {
        const int modal = el->takeModalRequest();
        if (modal >= 0)
            setPendingModal(el, modal == 1);
    }
    if (el->hasPushes() && !m_pushers.contains(el))
        m_pushers.append(el);       // push()es made before registration
    return n;
}

void WuiSync::unregisterSubtree(int id)
{
    Node* n = m_byId.take(id);
    if (!n)
        return;
    for (int c : std::as_const(n->children))
        unregisterSubtree(c);
    m_byObj.remove(n->el);
    disconnect(n->el, nullptr, this, nullptr);
    delete n;
}

void WuiSync::deliverFocus(WuiElement* el)
{
    el->takeFocusRequest();
    m_pendingFocus = el;
    flushFocus();
}

void WuiSync::flushFocus()
{
    if (!m_pendingFocus)
        return;
    Node* n = m_byObj.value(m_pendingFocus);
    if (!n || !anyHolder(n))
        return;          // held until the element is registered and someone watches
    m_pendingFocus = nullptr;
    const QJsonObject f{{"t", "focus"}, {"id", n->id}};
    // A focus() in answer to a viewer's event is that viewer's (§9.18a: when
    // that viewer's view holds the node — else every holder).
    if (m_actingPeer && m_actingPeer->live && visibleTo(m_actingPeer, n))
        sendTo(m_actingPeer, f);
    else
        sendHolders(n, f);
}

void WuiSync::setPendingModal(WuiElement* el, bool show)
{
    if (m_pendingModal && m_pendingModal != el)
        qWarning("Wui: a second showModal()/close() before the first reached a viewer drops the first");
    m_pendingModal = el;
    m_pendingModalShow = show;
}

void WuiSync::deliverModal(WuiElement* el, bool show)
{
    if (el->tag() != QLatin1String("dialog")) {
        el->takeModalRequest();           // WuiElement already warned; drop it
        return;
    }
    // Consume the request: m_pendingModal carries the intent now, and a stale
    // flag must not be replayed by a later unregister/re-register.
    el->takeModalRequest();
    setPendingModal(el, show);
    flushModal();
}

void WuiSync::flushModal()
{
    if (!m_pendingModal)
        return;
    Node* n = m_byObj.value(m_pendingModal);
    if (!n || !anyHolder(n))
        return;          // held until the element is registered and someone watches
    m_pendingModal = nullptr;
    const QJsonObject f{{"t", "modal"}, {"id", n->id}, {"show", m_pendingModalShow}};
    // Same routing as focus(): a modal in answer to a viewer's event (the
    // confirm that answers a click) is that viewer's; a server-initiated one
    // is every holder's.
    if (m_actingPeer && m_actingPeer->live && visibleTo(m_actingPeer, n))
        sendTo(m_actingPeer, f);
    else
        sendHolders(n, f);
}

void WuiSync::deliverPushes(WuiElement* el)
{
    if (!m_pushers.contains(el))
        m_pushers.append(el);
    flushPushes();
}

void WuiSync::flushPushes()
{
    for (int i = 0; i < m_pushers.size(); ) {
        WuiElement* el = m_pushers.at(i);
        Node* n = el ? m_byObj.value(el) : nullptr;
        if (el && !n) {
            ++i;         // not in the browser yet: sent after its insertion
            continue;
        }
        m_pushers.removeAt(i);
        if (!el)
            continue;
        // An event, not state: with nobody watching it is dropped. To every
        // viewer whose view holds it, also in answer to one viewer's event —
        // what a hook does with it is the page's business, not a reply —
        // unless the push names one viewer (§9.12a rule 14).
        const QList<WuiElement::Push> pushes = el->takePushes();
        if (!anyHolder(n))
            continue;
        for (const WuiElement::Push& push : pushes) {
            const QJsonObject f{{"t", "push"}, {"id", n->id}, {"name", push.name},
                                {"data", QJsonValue::fromVariant(plain(push.data))}};
            if (!push.viewer) {
                sendHolders(n, f);
                continue;
            }
            for (Peer* p : m_peers)
                if (p->serial == push.viewer && p->live && visibleTo(p, n))
                    sendTo(p, f);
        }
    }
}

void WuiSync::navigated(const QString& href, bool replace)
{
    broadcast({{"t", "nav"}, {"href", href}, {"replace", replace}});
    if (!perViewer())
        return;
    // The document's own navigation moves EVERYONE (§9.18a): each peer's view
    // follows the address bar the nav frame just moved.
    const QString path = WuiRouter::pathOf(href);
    for (Peer* p : QList<Peer*>(m_peers)) {
        if (!p->live || p->loc == path)
            continue;
        p->loc = path;
        refreshLocations();       // a route only the old view had may drop
        syncPeerView(p);
    }
    refreshLocations();
}

void WuiSync::back()
{
    const QJsonObject f{{"t", "back"}};
    if (m_actingPeer && m_actingPeer->live && !m_page->isBroadcast())
        sendTo(m_actingPeer, f);
    else
        broadcast(f);
}

void WuiSync::mediaChanged()
{
    WuiViewport* vp = m_page->viewport();
    if (!vp)
        return;
    broadcast({{"t", "env"}, {"media", QJsonArray::fromStringList(vp->media())}});
}

void WuiSync::onNotify()
{
    Node* n = m_byObj.value(sender());
    if (!n)
        return;
    const QStringList props = n->propsBySignal.value(senderSignalIndex());
    for (const QString& name : props) {
        const QJsonValue v = wireValue(n, name);
        // A NOTIFY that did not change what the browsers show is not news: a
        // re-run row binding (a Repeater reassigning modelData, §6.5.5) or a
        // QML `var` property, which notifies on every assignment.
        auto prev = n->sent.constFind(name);
        if (prev != n->sent.constEnd() && prev.value() == v)
            continue;
        n->sent.insert(name, v);
        QJsonObject f{{"t", "prop"}, {"id", n->id}, {"name", name}, {"value", v}};
        // Provenance (§9.1a mechanism 1): the value a peer just wrote is not
        // echoed back to it — the echo is an RTT stale. Every other peer gets
        // it, without an epoch: one viewer's typing is not a server write.
        if (n == m_applyingNode && name == m_applyingProp) {
            sendHolders(n, f, m_applyingPeer);
            continue;
        }
        // Every other change to an input-owned property is a deliberate server
        // write (mechanism 2): it gets a new epoch and wins over the browser —
        // also while no browser is attached, so it wins over a draft the
        // browser recovers on resume.
        if (n->epoch.contains(name))
            f.insert("epoch", ++n->epoch[name]);
        sendHolders(n, f);
    }
}

void WuiSync::onChildrenChanged()
{
    Node* n = m_byObj.value(sender());
    if (!n)
        return;
    const QList<WuiElement*>& now = n->el->childElements();
    QSet<Node*> keep;
    for (WuiElement* c : now)
        if (Node* cn = m_byObj.value(c); cn && cn->parent == n->id)
            keep.insert(cn);
    // Removals first, so the indices below are final positions.
    for (int cid : QVector<int>(n->children)) {
        Node* cn = m_byId.value(cid);
        if (cn && keep.contains(cn)) continue;
        n->children.removeAll(cid);
        if (perViewer()) {
            // §9.18a: a removal reaches the peers whose view HAD it — a route
            // dropping because its last viewer left must still tell that
            // viewer, even though the viewer no longer matches the pattern.
            for (Peer* p : QList<Peer*>(m_peers))
                if (p->nodes.contains(cid))
                    sendTo(p, {{"t", "rm"}, {"id", cid}});
            dropFromPeers(cid);
        } else {
            broadcast({{"t", "rm"}, {"id", cid}});
        }
        unregisterSubtree(cid);
    }
    // A simple walk of the new order (plans/020-wui.md §6.5.6 v1): insert the new,
    // move the misplaced. Correct and O(n); not minimal.
    for (int i = 0; i < now.size(); ++i) {
        Node* cn = m_byObj.value(now.at(i));
        if (!cn) {
            Node* added = registerSubtree(now.at(i), n->id, i);
            for (Peer* p : QList<Peer*>(m_peers))
                if (p->live && visibleTo(p, added))
                    sendSubtree(p, added, peerIndex(p, n, i));
            continue;
        }
        if (n->children.value(i) == cn->id)
            continue;
        n->children.removeAll(cn->id);
        n->children.insert(qMin(i, int(n->children.size())), cn->id);
        if (perViewer()) {
            // §9.18a: a move's index is per peer — among the siblings IT holds.
            for (Peer* p : QList<Peer*>(m_peers))
                if (p->live && visibleTo(p, cn))
                    sendTo(p, {{"t", "mv"}, {"id", cn->id}, {"parent", n->id},
                              {"index", peerIndex(p, n, n->children.indexOf(cn->id))}});
        } else {
            broadcast({{"t", "mv"}, {"id", cn->id}, {"parent", n->id}, {"index", i}});
        }
    }
    flushFocus();
    flushModal();
    flushPushes();
}

void WuiSync::onNodeDestroyed(QObject* obj)
{
    Node* n = m_byObj.value(obj);
    if (!n)
        return;      // already dropped through its parent's child-list change
    if (Node* p = m_byId.value(n->parent))
        p->children.removeAll(n->id);
    if (perViewer()) {
        for (Peer* p : QList<Peer*>(m_peers))
            if (p->nodes.contains(n->id))
                sendTo(p, {{"t", "rm"}, {"id", n->id}});
        dropFromPeers(n->id);
    } else {
        broadcast({{"t", "rm"}, {"id", n->id}});
    }
    unregisterSubtree(n->id);
}

// ------------------------------------------------------------------ inbound --

bool WuiSync::violation(Peer* p, const QString& why)
{
    ++p->violations;
    qWarning("Wui: refused inbound frame — %s", qPrintable(why));
    if (p->violations <= kMaxViolations)
        return false;
    qWarning("Wui: %d refused frames — closing the connection", p->violations);
    closePeer(p, 1008, QStringLiteral("policy violation"));
    return true;
}

bool WuiSync::interactive(Node* n) const
{
    if (n->spec->props.contains("disabled") && n->el->property("disabled").toBool())
        return false;
    for (Node* a = n; a; a = m_byId.value(a->parent))
        if (!a->el->isVisible())
            return false;
    return true;
}

void WuiSync::onMessage(const QString& text)
{
    Peer* p = peerOf(sender());
    if (!p)
        return;
    // Rule 6: a token bucket. Refilled by elapsed time, so a quiet connection
    // can still burst (a paste, a fast double click).
    p->tokens = qMin(kRateBurst, p->tokens + p->clock.restart() * kRatePerSec / 1000.0);
    if (p->tokens < 1) {
        violation(p, QStringLiteral("rate limit"));
        return;
    }
    p->tokens -= 1;

    if (text.size() > 2 * kMaxString) {
        violation(p, QStringLiteral("oversized frame"));
        return;
    }
    const QJsonObject f = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString t = f.value("t").toString();
    if (t == "env") {
        if (p->live || !p->envTimer) {
            violation(p, QStringLiteral("unexpected env"));
            return;
        }
        handleEnv(p, f);
        return;
    }
    if (!p->live) {
        violation(p, QStringLiteral("'%1' before the dump").arg(t.left(32)));
        return;
    }
    if (t == "loc") {
        if (!m_page->router()) {
            violation(p, QStringLiteral("loc without a Router"));
            return;
        }
        // §9.18a: a per-viewer move is the mover's own — never rebroadcast.
        if (perViewer()) {
            applyLocation(p, f.value("href"));
            return;
        }
        if (applyLocation(p, f.value("href")) && m_page->isBroadcast())
            broadcast({{"t", "nav"}, {"href", m_page->router()->href()}, {"replace", false}}, p);
        return;
    }
    if (t == "bp") {
        if (!m_page->viewport()) {
            violation(p, QStringLiteral("bp without a Viewport"));
            return;
        }
        applyBreakpoint(p, f.value("index"));
        return;
    }
    if (t != "ev" && t != "set" && t != "hook") {
        violation(p, QStringLiteral("unknown frame type '%1'").arg(t.left(32)));
        return;
    }
    // Rule 1: a node of THIS document's tree, still alive.
    Node* n = m_byId.value(f.value("id").toInt(-1));
    if (!n) {
        violation(p, QStringLiteral("unknown node %1").arg(f.value("id").toInt(-1)));
        return;
    }
    // … and (§9.18a) inside the peer's own view: another viewer's route is not
    // this peer's business, however valid the frame itself is.
    if (perViewer() && !visibleTo(p, n)) {
        violation(p, QStringLiteral("node %1 is not in this viewer's view").arg(n->id));
        return;
    }
    if (t == "ev")
        handleEvent(p, n, f);
    else if (t == "set")
        handleSet(p, n, f);
    else
        handleHook(p, n, f);
}

void WuiSync::handleEnv(Peer* p, const QJsonObject& f)
{
    // A refused value counts as a violation — which may close (and delete) the
    // peer: check it is still there before every further use.
    if (f.contains("loc") && m_page->router()) {
        applyLocation(p, f.value("loc"));
        if (!m_peers.contains(p))
            return;
    }
    if (f.contains("bp") && m_page->viewport()) {
        applyBreakpoint(p, f.value("bp"));
        if (!m_peers.contains(p))
            return;
    }
    dump(p);
}

bool WuiSync::applyLocation(Peer* p, const QJsonValue& href)
{
    if (!href.isString() || href.toString().size() > kMaxHref) {
        violation(p, QStringLiteral("bad location"));
        return false;
    }
    if (perViewer()) {
        // §9.18a: the location is THIS peer's view. A newcomer's picks its own
        // dump (the document's path stands); a live peer's move also becomes
        // the document path (the last navigation wins), refreshes the union,
        // and re-diffs exactly this peer's stream.
        p->loc = WuiRouter::pathOf(href.toString());
        if (p->live) {
            m_page->router()->applyLocation(href.toString());
            refreshLocations();
            syncPeerView(p);
        } else {
            refreshLocations();     // the route it lands on exists for its dump
        }
        return true;
    }
    // A broadcast document's route is shared: a newcomer follows it (dump()
    // sends it) rather than moving everyone to where it happened to land.
    if (m_page->isBroadcast() && !p->live)
        return true;
    m_page->router()->applyLocation(href.toString());
    return true;
}

bool WuiSync::applyBreakpoint(Peer* p, const QJsonValue& index)
{
    WuiViewport* vp = m_page->viewport();
    const double d = index.toDouble(-2);
    if (!index.isDouble() || d != double(int(d)) || d < -1 || d >= vp->count()) {
        violation(p, QStringLiteral("bad breakpoint"));
        return false;
    }
    if (m_page->isBroadcast()) {
        if (!m_warnedSharedViewport) {
            m_warnedSharedViewport = true;
            qInfo("Wui: broadcast — Viewport follows no single window and stays at "
                  "its fallback (style per window with CSS @media)");
        }
        return true;
    }
    vp->applyIndex(int(d));
    return true;
}

void WuiSync::handleEvent(Peer* p, Node* n, const QJsonObject& f)
{
    const QString name = f.value("name").toString();
    auto it = n->spec->events.constFind(name);
    if (it == n->spec->events.constEnd()) {
        violation(p, QStringLiteral("no event '%1' on <%2>").arg(name.left(32), n->el->tag()));
        return;
    }
    // Rule 2: only an event the document handles. A forged `clicked` for a
    // button with no onClicked has nothing to do and is refused.
    const QMetaMethod sig = findSignal(n->el, name);
    if (!sig.isValid() || !n->el->hasHandler(sig)) {
        violation(p, QStringLiteral("unhandled event '%1'").arg(name));
        return;
    }
    // Rule 3: a real browser fires nothing on a disabled or hidden node; a
    // click racing a disable is legitimate, so this drops without counting.
    if (!interactive(n))
        return;

    // Rule 5: exactly the declared arguments, each of its declared type.
    const QJsonArray args = f.value("args").toArray();
    const QStringList& types = it.value().argTypes;
    if (args.size() != types.size() || types.size() != sig.parameterCount()) {
        violation(p, QStringLiteral("'%1' takes %2 argument(s)").arg(name).arg(types.size()));
        return;
    }
    QVariantList vals;
    for (int i = 0; i < types.size(); ++i) {
        QVariant v;
        if (!fromWire(args.at(i), types.at(i), &v)) {
            violation(p, QStringLiteral("'%1' argument %2 is not a %3").arg(name).arg(i).arg(types.at(i)));
            return;
        }
        v.convert(sig.parameterMetaType(i));
        vals << v;
    }
    QVarLengthArray<void*, 8> argv;
    argv.append(nullptr);
    for (QVariant& v : vals)
        argv.append(v.data());
    m_actingPeer = p;
    QMetaObject::metacall(n->el, QMetaObject::InvokeMetaMethod, sig.methodIndex(), argv.data());
    m_actingPeer = nullptr;
}

void WuiSync::handleSet(Peer* p, Node* n, const QJsonObject& f)
{
    const QString name = f.value("name").toString();
    // Rule 4: only an input-owned property — the rest of the tree is the
    // server's, whatever the payload says.
    auto it = n->spec->props.constFind(name);
    if (it == n->spec->props.constEnd() || !it.value().owned) {
        violation(p, QStringLiteral("'%1' is not client-writable on <%2>").arg(name.left(32), n->el->tag()));
        return;
    }
    QVariant v;
    if (!fromWire(f.value("value"), it.value().type, &v)) {
        violation(p, QStringLiteral("'%1' is not a %2").arg(name, it.value().type));
        return;
    }
    if (!interactive(n))
        return;
    // Server wins (§9.1a mechanism 2): an edit made before the browser saw the
    // server's latest deliberate write is stale — drop it, quietly.
    if (f.value("epoch").toInt(-1) < n->epoch.value(name))
        return;

    m_applyingPeer = p;
    m_applyingNode = n;
    m_applyingProp = name;
    m_actingPeer = p;
    n->el->setProperty(name.toUtf8().constData(), v);
    m_applyingPeer = nullptr;
    m_applyingNode = nullptr;
    m_applyingProp.clear();
    m_actingPeer = nullptr;
}

bool WuiSync::isHookSignal(Node* n, const QMetaMethod& sig) const
{
    // Declared by the document on this element (`Div { signal picked(var p) }`
    // or a component built on one): above every C++ level of the class chain…
    const QMetaObject* cpp = n->el->metaObject();
    while (cpp && cpp != &WuiElement::staticMetaObject && cpp != &WuiPage::staticMetaObject)
        cpp = cpp->superClass();
    if (!cpp || sig.methodIndex() < cpp->methodCount())
        return false;
    // … and not a schema event (those carry typed, extracted arguments) …
    if (n->spec->events.contains(QString::fromUtf8(sig.name())))
        return false;
    // … nor a property's change signal (a QML `property` declares one).
    const QMetaObject* mo = n->el->metaObject();
    for (int i = 0; i < mo->propertyCount(); ++i)
        if (mo->property(i).notifySignalIndex() == sig.methodIndex())
            return false;
    return sig.parameterCount() == 0
        || (sig.parameterCount() == 1 && sig.parameterMetaType(0) == QMetaType::fromType<QVariant>());
}

void WuiSync::handleHook(Peer* p, Node* n, const QJsonObject& f)
{
    // Rule 7 (§9.9b): a hook's emit is an event like any other — on a node that
    // has a hook, naming a signal the document declared for it and handles.
    if (n->el->hookName().isEmpty()) {
        violation(p, QStringLiteral("hook frame for <%1> without a hook").arg(n->el->tag()));
        return;
    }
    const QString name = f.value("name").toString();
    const QMetaMethod sig = findSignal(n->el, name);
    if (!sig.isValid() || !isHookSignal(n, sig)) {
        violation(p, QStringLiteral("'%1' is not a hook signal of <%2>").arg(name.left(32), n->el->tag()));
        return;
    }
    if (!n->el->hasHandler(sig)) {
        violation(p, QStringLiteral("unhandled hook signal '%1'").arg(name));
        return;
    }
    if (!interactive(n))
        return;
    // The payload is free-form JSON (a chart's point, a map's bounds), capped
    // by the frame size; the handler gets it as plain JS data.
    QVariant data = f.value("data").toVariant();
    void* argv[] = {nullptr, &data};
    m_actingPeer = p;
    QMetaObject::metacall(n->el, QMetaObject::InvokeMetaMethod, sig.methodIndex(), argv);
    m_actingPeer = nullptr;
}

// -------------------------------------------------------- server-side render --
// plans/020-wui.md §9.13b. The HTML mirrors what the patcher builds from the same
// `ins` frames (lib/web/wui.js _ins/_apply), so hydration finds every element
// where the dump says it is: element first, then its `text`, its `html`
// markup, its children. Every element carries `data-wid`; the browser takes
// the element by it instead of creating one. Nothing here is a second source
// of truth — a difference only costs a patch at hydration, never correctness:
// the browser re-applies every prop from the embedded frames.

namespace {

// String(v), as the patcher's setAttribute would see it.
QString jsString(const QJsonValue& v)
{
    if (v.isString()) return v.toString();
    if (v.isBool()) return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (v.isDouble()) return QString::number(v.toDouble(), 'g', QLocale::FloatingPointShortest);
    if (v.isArray()) {
        QStringList parts;
        for (const QJsonValue& e : v.toArray()) parts << jsString(e);
        return parts.join(u',');
    }
    return {};
}

// One element's attributes, with setAttribute semantics (a later write of
// the same name replaces the earlier one, as the patcher's would).
struct Attrs {
    struct Entry { QString name; QJsonValue v; bool keepEmpty; };
    QList<Entry> list;
    void set(const QString& name, const QJsonValue& v, bool keepEmpty = false)
    {
        for (auto& p : list)
            if (p.name == name) { p.v = v; p.keepEmpty = keepEmpty; return; }
        list.append({name, v, keepEmpty});
    }
    QString text() const
    {
        QString out;
        for (const auto& p : list) {
            const QJsonValue& v = p.v;
            // setAttr(): null / false / "" remove the attribute (a `var` prop
            // keeps "" — §9.17), true is bare.
            if (v.isNull() || v.isUndefined() || (v.isBool() && !v.toBool())
                || (v.isString() && v.toString().isEmpty() && !p.keepEmpty))
                continue;
            out += u' ' + p.name;
            if (!(v.isBool()))
                out += QStringLiteral("=\"") + wuihtml::escape(jsString(v)) + u'"';
        }
        return out;
    }
};

} // namespace

QString WuiSync::renderAttrs(Node* n, bool root) const
{
    Attrs a;
    QStringList style;
    bool hidden = false;
    const QString tag = n->el->tag().toLower();
    // Only what the `ins` carries: the patcher never applies a default.
    const QJsonObject props = propsOf(n, true);
    for (const QString& name : n->spec->propOrder) {
        if (!props.contains(name))
            continue;
        const PropSpec& s = n->spec->props[name];
        const QJsonValue v = props.value(name);
        if (s.route == "class") {
            QStringList cls;
            for (const QJsonValue& c : v.toArray()) cls << jsString(c);
            a.set(QStringLiteral("class"), cls.join(u' '));
        } else if (s.route == "visible") {
            hidden = v.isBool() && !v.toBool();
        } else if (s.route == "css") {
            const QJsonObject css = v.toObject();
            for (auto it = css.begin(); it != css.end(); ++it) {
                const QString prop = wuihtml::cssName(it.key());
                const QString val = jsString(it.value());
                // A value that could close the declaration early is not emitted;
                // the browser applies it at hydration.
                if (!wuihtml::validName(prop.startsWith(u'-') ? prop.mid(1) : prop)
                    || val.contains(u';') || val.isEmpty())
                    continue;
                style << prop + QStringLiteral(": ") + val;
            }
        } else if (s.route == "attrs") {
            const QJsonObject m = v.toObject();
            for (auto it = m.begin(); it != m.end(); ++it)
                if (wuihtml::validName(it.key()) && it.key().toLower() != "data-wid")
                    a.set(it.key().toLower(), it.value());
        } else if (s.route == "attr") {
            if (root && name == "title")
                continue;                 // the page's title is the document's
            a.set(s.attrName.isEmpty() ? name.toLower() : s.attrName, v, s.type == "var");
        } else if (s.route == "prop") {
            if (name == "value" && (tag == "textarea" || tag == "select"))
                continue;                 // content / the selected option: hydration
            a.set(name.toLower(), v);
        }
    }
    if (hidden) {                         // visible:false wins over css.display (§9.4a)
        style.removeIf([](const QString& d) { return d.startsWith(QLatin1String("display:")); });
        style << QStringLiteral("display: none");
    }
    if (!style.isEmpty())
        a.set(QStringLiteral("style"), style.join(QStringLiteral("; ")) + u';');   // as CSSOM serializes it
    if (root) {
        for (qsizetype i = a.list.size() - 1; i >= 0; --i)
            if (a.list.at(i).name == "id")
                a.list.removeAt(i);       // #wui keeps its id
    }
    return a.text();
}

void WuiSync::renderNode(Node* n, QString& out) const
{
    const QString tag = n->el->tag().toLower();
    if (n->el != m_page) {
        // A tag the parser would not read back as this element, or one whose
        // content is raw text: left out, the browser creates it at hydration.
        if (!wuihtml::validName(tag) || wuihtml::isRawText(tag))
            return;
        out += u'<' + tag + QStringLiteral(" data-wid=\"") + QString::number(n->id) + u'"'
               + renderAttrs(n, false) + u'>';
        if (wuihtml::isVoid(tag))
            return;
    }
    const QString text = n->sent.value("text").toString();
    if (tag == "textarea")
        out += wuihtml::escape(n->sent.value("value").toString());     // its value IS its content
    else if (!text.isEmpty() && n->el != m_page)
        out += wuihtml::escape(text);
    const QString html = n->sent.value("html").toString();
    if (!html.isEmpty())
        out += wuihtml::sanitizeInline(html);
    for (int c : n->children)
        if (Node* cn = m_byId.value(c); cn && visibleAt(cn, m_renderLoc))
            renderNode(cn, out);
    if (n->el != m_page)
        out += QStringLiteral("</") + tag + u'>';
}

void WuiSync::dumpFrames(Node* n, int index, QJsonArray& out) const
{
    out.append(insFrame(n, index));
    int held = 0;    // under render()'s projection: the held siblings' index
    for (int i = 0; i < n->children.size(); ++i) {
        if (Node* c = m_byId.value(n->children.at(i)); c && visibleAt(c, m_renderLoc))
            dumpFrames(c, held++, out);
    }
}

QVariantMap WuiSync::render(const QString& renderLoc)
{
    start();
    Node* root = m_byObj.value(m_page);
    if (!root)
        return {};
    // §9.18a: a per-viewer broadcast page renders THIS location's projection —
    // its route joins the union for the render (so the delegate exists) and
    // leaves it after; the document's own path is never touched.
    QStringList restore;
    if (!renderLoc.isEmpty() && perViewer()) {
        restore = m_page->router()->peerLocations();
        QStringList with = restore;
        with.append(WuiRouter::pathOf(renderLoc));
        m_page->router()->setPeerLocations(with);
        m_renderLoc = WuiRouter::pathOf(renderLoc);
    }
    QString body;
    renderNode(root, body);

    // <head>: the order the patcher's _sheets() arrives at — every element's
    // `styles` by node id, then Page.stylesheets, first use wins.
    QStringList sheets;
    QList<int> ids = m_byId.keys();
    std::sort(ids.begin(), ids.end());
    auto add = [&sheets](const QJsonValue& list) {
        for (const QJsonValue& h : list.toArray()) {
            const QString s = jsString(h);
            if (!s.isEmpty() && !sheets.contains(s))
                sheets << s;
        }
    };
    for (int id : ids)
        add(m_byId.value(id)->sent.value("styles"));
    add(root->sent.value("stylesheets"));

    QJsonArray frames;
    dumpFrames(root, 0, frames);
    const QJsonObject state{{"schema", schema().wire}, {"nodes", frames}};
    // Inline in a <script type="application/json">: no `<` may survive, or a
    // string holding "</script>" would end the element. JSON has `<` only
    // inside strings, where < means the same.
    QString json = QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact));
    json.replace(u'<', QStringLiteral("\\u003c"));

    QVariantMap out{{"html", body},
                    {"rootAttrs", renderAttrs(root, true)},
                    {"title", root->sent.value("title").toString()},
                    {"stylesheets", sheets},
                    {"state", json}};
    // §9.18a: undo the render's seat at the union — it was never a viewer.
    m_renderLoc.clear();
    if (!restore.isEmpty())
        m_page->router()->setPeerLocations(restore);
    return out;
}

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
#include <QRegularExpression>
#include <QTimer>
#include <QtDebug>

#include <algorithm>
#include <climits>
#include <functional>
#include <utility>

namespace {

constexpr int kMaxString = 64 * 1024;     // §9.9b rule 5: a form field, not a file upload
constexpr double kRatePerSec = 100;       // §9.9b rule 6: sustained inbound frames/s
constexpr double kRateBurst = 200;
constexpr int kMaxViolations = 20;
constexpr int kMaxHref = 2048;            // a location the browser reports
constexpr int kEnvTimeoutMs = 2000;       // a peer that never answers `env` gets defaults
constexpr int kHoldRouteMs = 10000;       // from a server render to its browser's connection
constexpr int kMaxHeldRoutes = 16;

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
        for (const QJsonValue& a : it.value().toObject().value("args").toArray()) {
            e.argNames << a.toArray().at(0).toString();
            e.argTypes << a.toArray().at(1).toString();
        }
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

QString textOf(const QJsonObject& frame)
{
    return QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact));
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
// (rule 5) — never coerces a wrong-typed payload into shape. The length of a
// string is not its type: see offers().
bool fromWire(const QJsonValue& v, const QString& type, QVariant* out)
{
    if (type == "string") {
        if (!v.isString()) return false;
        *out = v.toString();
    } else if (type == "bool") {
        if (!v.isBool()) return false;
        *out = v.toBool();
    } else if (type == "int") {
        if (!v.isDouble()) return false;
        const double d = v.toDouble();
        if (!(d >= INT_MIN && d <= INT_MAX) || d != double(int(d))) return false;
        *out = int(d);
    } else if (type == "real") {
        if (!v.isDouble()) return false;
        *out = v.toDouble();
    } else {
        return false;          // owned props / event args are scalar by design
    }
    return true;
}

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
    for (Node* n : std::as_const(m_byId)) {
        n->el->setWatched(false);
        delete n;
    }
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

bool WuiSync::hasViewer(int serial, QObject* el) const
{
    const Node* n = el ? m_byObj.value(el) : nullptr;
    for (Peer* p : m_peers)
        if (p->serial == serial && p->live)
            return !el || (n && holds(p, n));
    return false;
}

int WuiSync::viewersOf(QObject* el) const
{
    const Node* n = m_byObj.value(el);
    int count = 0;
    for (Peer* p : m_peers)
        count += n && holds(p, n) ? 1 : 0;
    return count;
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
        if (p->key == ch && !p->gone)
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

// `n` with everything below it that the peer's view has.
void WuiSync::sendSubtree(Peer* p, Node* n, int index)
{
    sendTo(p, insFrame(n, index));
    p->nodes.insert(n->id);
    const QString view = viewOf(p);
    int held = 0;    // the peer's index counts only the siblings it holds
    for (int c : n->children)
        if (Node* cn = m_byId.value(c); cn && viewHas(view, n, cn))
            sendSubtree(p, cn, held++);
}

void WuiSync::sendTo(Peer* p, const QJsonObject& frame)
{
    sendText(p, textOf(frame));
}

void WuiSync::sendText(Peer* p, const QString& text)
{
    if (p->gone || !p->ch || !p->send.isValid())
        return;
    ++m_sending;
    if (p->sendArg == 1)
        p->send.invoke(p->ch, Qt::DirectConnection, Q_ARG(QJSValue, QJSValue(text)));
    else if (p->sendArg == 2)
        p->send.invoke(p->ch, Qt::DirectConnection, Q_ARG(QVariant, QVariant(text)));
    else
        p->send.invoke(p->ch, Qt::DirectConnection, Q_ARG(QString, text));
    --m_sending;
}

void WuiSync::broadcast(const QJsonObject& frame, Peer* except)
{
    const QString text = textOf(frame);
    for (Peer* p : QList<Peer*>(m_peers))
        if (p->live && p != except)
            sendText(p, text);
}

void WuiSync::onChannelClosed()
{
    channelGone(sender());
}

void WuiSync::onChannelDestroyed(QObject* obj)
{
    channelGone(obj);          // a socket wrapper may die without `closed`
}

void WuiSync::channelGone(QObject* ch)
{
    Peer* p = peerOf(ch);
    if (!p)
        return;
    if (!m_sending) {
        dropPeer(p, false);
        return;
    }
    // Inside a send(): some loop up the stack still holds this peer.
    p->gone = true;
    QMetaObject::invokeMethod(this, [this, p, serial = p->serial] {
        if (m_peers.contains(p) && p->serial == serial)
            dropPeer(p, false);
    }, Qt::QueuedConnection);
}

void WuiSync::dropPeer(Peer* p, bool refused)
{
    if (!m_peers.removeOne(p))
        return;
    if (p->ch)
        disconnect(p->ch, nullptr, this, nullptr);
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

// No location known: the whole document.
QString WuiSync::viewOf(const Peer* p) const
{
    return perViewer() ? p->loc.path : QString();
}

bool WuiSync::viewHas(const QString& path, const Node* parent, const Node* child)
{
    QVariantMap params;
    return path.isEmpty() || !child->route || parent->route
        || WuiRouter::matchesPath(child->route->path(), path, &params);
}

bool WuiSync::anyHolder(const Node* n) const
{
    return std::any_of(m_peers.begin(), m_peers.end(), [n](const Peer* p) { return holds(p, n); });
}

void WuiSync::sendHolders(const Node* n, const QJsonObject& frame, const Peer* except)
{
    QString text;
    for (Peer* p : QList<Peer*>(m_peers)) {
        if (p == except || !holds(p, n))
            continue;
        if (text.isEmpty())
            text = textOf(frame);
        sendText(p, text);
    }
}

void WuiSync::sendActing(const Node* n, const QJsonObject& frame)
{
    if (m_actingPeer && holds(m_actingPeer, n))
        sendTo(m_actingPeer, frame);
    else
        sendHolders(n, frame);
}

// The union follows the peers: a route lives while any viewer — or the
// document — is on it. setPeerLocations emits locationsChanged only on a real
// change, which is what re-runs the routes' evaluate().
void WuiSync::refreshLocations()
{
    if (!perViewer())
        return;
    QStringList paths;
    for (Peer* p : m_peers)
        if (!p->loc.path.isEmpty())
            paths << p->loc.path;   // a peer mid-env-handshake counts too: its route must exist for its dump
    for (const Held& h : m_held)
        paths << h.path;
    m_page->router()->setPeerLocations(paths);
}

// Bring ONE peer's stream to its view: `rm` for what its old location had, then
// `ins` for what the new one shows (parents first). Every other peer's stream is
// untouched — that is the whole §9.18a projection.
void WuiSync::syncPeerView(Peer* p)
{
    if (!p->live || !perViewer())
        return;
    Node* root = m_byObj.value(m_page);
    if (!root)
        return;
    const QString view = viewOf(p);
    QSet<int> want;
    QList<std::pair<Node*, int>> entering;       // with the index among the siblings it holds
    std::function<void(Node*, int)> walk = [&](Node* n, int index) {
        want.insert(n->id);
        if (!p->nodes.contains(n->id))
            entering.append({n, index});
        int held = 0;
        for (int c : n->children)
            if (Node* cn = m_byId.value(c); cn && viewHas(view, n, cn))
                walk(cn, held++);
    };
    walk(root, 0);
    const QSet<int> had = std::exchange(p->nodes, want);
    p->left = had - want;
    for (int id : std::as_const(p->left))
        if (Node* n = m_byId.value(id); n && want.contains(n->parent))
            sendTo(p, {{"t", "rm"}, {"id", id}});       // what is below it goes along
    for (const auto& [n, index] : std::as_const(entering))
        sendTo(p, insFrame(n, index));
    if (!p->left.isEmpty() || !entering.isEmpty())
        emit viewersChanged();                          // viewersOf() did
}

void WuiSync::dropFromPeers(int id)
{
    if (Node* n = m_byId.value(id)) {
        for (Peer* p : std::as_const(m_peers))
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
    QJsonObject f{{"t", "ins"}, {"id", n->id}, {"parent", n->parent}, {"index", index},
                  {"tag", n->el->tag()}, {"props", propsOf(n, true)},
                  {"listen", QJsonArray::fromStringList(n->listen)}};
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
    connect(el, &WuiElement::tagChanged, this, &WuiSync::onTagChanged);
    connect(el, &WuiElement::handlersChanged, this, &WuiSync::onHandlersChanged);
    n->listen = listenedEvents(n);
    el->setWatched(true);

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
    if (n->el) {
        m_byObj.remove(n->el);
        n->el->setWatched(false);
        disconnect(n->el, nullptr, this, nullptr);
    }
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
    sendActing(n, f);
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
    sendActing(n, f);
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
            for (Peer* p : QList<Peer*>(m_peers))
                if (p->serial == push.viewer && holds(p, n))
                    sendTo(p, f);
        }
    }
}

void WuiSync::navigated(const WuiRouter::Location& to, bool replace)
{
    const QJsonObject nav{{"t", "nav"}, {"href", m_page->router()->hrefOf(to)}, {"replace", replace}};
    if (!perViewer()) {
        broadcast(nav);
        return;
    }
    // The document's own navigation moves EVERYONE (§9.18a): each peer's view
    // follows its address bar.
    for (Peer* p : QList<Peer*>(m_peers)) {
        if (!p->live || (p->loc == to && !replace))
            continue;
        p->loc = to;
        sendTo(p, nav);
    }
    refreshLocations();       // may navigate again: a redirect
    for (Peer* p : QList<Peer*>(m_peers))
        syncPeerView(p);
}

void WuiSync::back()
{
    // The history is the browser's own: only a route all viewers share takes
    // all of them back for one viewer's click.
    const QJsonObject f{{"t", "back"}};
    if (m_actingPeer && m_actingPeer->live && (!m_page->isBroadcast() || perViewer()))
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
        if (n == m_applyingNode && name == m_applyingProp)
            continue;          // handleSet() sends what it ends up as
        n->sent.insert(name, v);
        QJsonObject f{{"t", "prop"}, {"id", n->id}, {"name", name}, {"value", v}};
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
    diffChildren(n);
    flushFocus();
    flushModal();
    flushPushes();
}

void WuiSync::diffChildren(Node* n)
{
    const QList<WuiElement*> now = n->el->childElements();
    QSet<int> keep;
    for (WuiElement* c : now)
        if (Node* cn = m_byObj.value(c); cn && cn->parent == n->id)
            keep.insert(cn->id);
    // Removals first, so the indices below are final positions.
    for (int cid : QVector<int>(n->children))
        if (!keep.contains(cid))
            removeNode(m_byId.value(cid));
    // A simple walk of the new order (plans/020-wui.md §6.5.6 v1): insert the new,
    // move the misplaced. Correct and O(n); not minimal. An index is per peer —
    // among the siblings IT holds (§9.18a).
    struct View { Peer* p; QString path; int held = 0; };
    QList<View> views;
    for (Peer* p : std::as_const(m_peers))
        if (holds(p, n))
            views.append({p, viewOf(p)});
    for (int i = 0; i < now.size(); ++i) {
        Node* cn = m_byObj.value(now.at(i));
        if (cn && cn->parent != n->id) {
            removeNode(cn);              // it was another element's child
            cn = nullptr;
        }
        const bool added = !cn, moved = cn && n->children.value(i) != cn->id;
        if (added) {
            cn = registerSubtree(now.at(i), n->id, i);
        } else if (moved) {
            n->children.removeAll(cn->id);
            n->children.insert(qMin(i, int(n->children.size())), cn->id);
        }
        for (View& v : views) {
            if (!viewHas(v.path, n, cn))
                continue;
            if (added)
                sendSubtree(v.p, cn, v.held);
            else if (moved)
                sendTo(v.p, {{"t", "mv"}, {"id", cn->id}, {"parent", n->id}, {"index", v.held}});
            ++v.held;
        }
    }
}

// A removal reaches the peers that HAVE the node — also one whose view no longer
// matches (§9.18a: a route that drops because its last viewer left).
void WuiSync::removeNode(Node* n)
{
    if (!n)
        return;
    const int id = n->id;
    if (Node* parent = m_byId.value(n->parent))
        parent->children.removeAll(id);
    sendHolders(n, {{"t", "rm"}, {"id", id}});
    dropFromPeers(id);
    unregisterSubtree(id);
}

void WuiSync::onNodeDestroyed(QObject* obj)
{
    // Unknown when it was dropped already, by its parent's child-list change.
    if (Node* n = m_byObj.take(obj)) {
        n->el = nullptr;         // from ~QObject: no WuiElement any more
        removeNode(n);
    }
}

// Another tag is another element for a browser.
void WuiSync::onTagChanged()
{
    Node* n = m_byObj.value(sender());
    Node* parent = n ? m_byId.value(n->parent) : nullptr;
    if (!parent)
        return;
    removeNode(n);
    diffChildren(parent);
}

// A handler came or went (`button.clicked.connect(…)`, a Connections target):
// the browsers listen for the events that are handled, no others.
void WuiSync::onHandlersChanged()
{
    if (Node* n = m_byObj.value(sender()))
        refreshListen(n);
}

void WuiSync::refreshListen(Node* n)
{
    const QStringList now = listenedEvents(n);
    if (now == n->listen)
        return;
    n->listen = now;
    sendHolders(n, {{"t", "listen"}, {"id", n->id}, {"listen", QJsonArray::fromStringList(now)}});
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

namespace {

// Is the boolean attribute on, set as the typed property or through `attrs`?
// (There, as in the browser: null, false and "" take it off.)
QVariant attribute(const WuiElement* el, const char* name)
{
    const QVariant typed = plain(el->property(name));
    if (typed.isValid() && !typed.isNull() && typed != QVariant(false))
        return typed;
    const QVariantMap attrs = el->property("attrs").toMap();
    for (auto it = attrs.begin(); it != attrs.end(); ++it)
        if (it.key().compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return plain(it.value());
    return {};
}

bool isSet(const WuiElement* el, const char* name)
{
    const QJsonValue v = QJsonValue::fromVariant(attribute(el, name));
    return !v.isNull() && !v.isUndefined() && v != QJsonValue(false) && v != QJsonValue(QString());
}

bool isTag(const WuiElement* el, const char* tag)
{
    return el->tag().compare(QLatin1String(tag), Qt::CaseInsensitive) == 0;
}

} // namespace

// Rule 3: would a browser let the user operate it?
bool WuiSync::interactive(Node* n) const
{
    const bool control = n->spec->props.contains("disabled");
    if (control && isSet(n->el, "disabled"))
        return false;
    const WuiElement* below = nullptr;       // the child of `a` that n is in
    for (Node* a = n; a; a = m_byId.value(a->parent)) {
        if (!a->el->isVisible())
            return false;
        // HTML: a disabled fieldset disables the controls in it, except those in
        // its first legend.
        if (control && below && isTag(a->el, "fieldset") && isSet(a->el, "disabled")) {
            const QList<WuiElement*>& kids = a->el->childElements();
            const auto legend = std::find_if(kids.begin(), kids.end(),
                                             [](const WuiElement* k) { return isTag(k, "legend"); });
            if (legend == kids.end() || *legend != below)
                return false;
        }
        below = a->el;
    }
    return true;
}

// Rules 4 and 5: could the control, as the device has it, hold this value once
// the user is done with it? What it holds already is always fine.
bool WuiSync::offers(Node* n, const QString& prop, const QVariant& v) const
{
    if (v.metaType() != QMetaType::fromType<QString>())
        return true;
    const QString value = v.toString();
    const bool owned = prop == "value" && n->spec->props.value(prop).owned;
    const QString has = owned ? n->el->property("value").toString() : QString();
    if (owned && value == has)
        return true;
    if (value.size() > qMax(qsizetype(kMaxString), has.size()))
        return false;
    if (!owned)
        return true;
    if (isTag(n->el, "select"))
        return selectOffers(n, value);
    // As in HTML, `readonly` and `maxlength` are for the types one writes in.
    static const QSet<QString> unwritten{"checkbox", "radio", "range", "color"};
    static const QSet<QString> unlimited{"number", "date", "time"};
    const QString type = n->spec->props.contains("type") ? wireValue(n, "type").toString() : QString();
    if (unwritten.contains(type))
        return true;
    if (isSet(n->el, "readOnly"))
        return false;
    bool limited = false;
    const int most = attribute(n->el, "maxLength").toInt(&limited);
    // A longer text the document put there may still be shortened.
    return !limited || most < 0 || unlimited.contains(type) || value.size() <= qMax(qsizetype(most), has.size());
}

bool WuiSync::selectOffers(Node* n, const QString& value) const
{
    if (!n->el->hookName().isEmpty())
        return true;                         // its options may be the hook's
    for (int c : std::as_const(n->children)) {
        Node* o = m_byId.value(c);
        if (!o || isSet(o->el, "disabled"))
            continue;
        if (isTag(o->el, "optgroup")) {
            if (selectOffers(o, value))
                return true;
            continue;
        }
        // An option without a value stands for its text.
        const QVariant own = attribute(o->el, "value");
        if (value == (own.isValid() && !own.isNull() ? jsString(QJsonValue::fromVariant(own))
                                                     : o->el->property("text").toString().simplified()))
            return true;
    }
    return false;
}

void WuiSync::settle(Node* n, const QString& prop)
{
    const QJsonValue v = wireValue(n, prop);
    n->sent.insert(prop, v);
    // The new epoch goes to every holder: a write that still carries the old one
    // is dropped.
    sendHolders(n, {{"t", "prop"}, {"id", n->id}, {"name", prop}, {"value", v}, {"epoch", ++n->epoch[prop]}});
}

// Too long to look at (a huge paste). Not counted, a browser does send it: the
// field gets the value the device has. `set` starts with these three.
void WuiSync::handleOversized(Peer* p, const QString& text)
{
    if (!std::exchange(p->warnedSize, true))
        qWarning("Wui: refused a frame of %lld characters", qlonglong(text.size()));
    static const QRegularExpression head(
        QStringLiteral(R"re(^\{"t":"set","id":(\d{1,9}),"name":"(\w{1,32})",)re"));
    const auto m = head.match(text.left(128));
    Node* n = m.hasMatch() ? m_byId.value(m.captured(1).toInt()) : nullptr;
    if (n && holds(p, n) && n->spec->props.value(m.captured(2)).owned)
        settle(n, m.captured(2));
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
        handleOversized(p, text);
        return;
    }
    const QJsonObject f = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString t = f.value("t").toString();
    if (t == "ping") {
        // The browser's question whether anybody is still there. Frames are handled
        // in order, so the answer also says that everything before it has arrived.
        sendTo(p, QJsonObject{{"t", "pong"}});
        return;
    }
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
        applyLocation(p, f.value("href"));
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
    // Rule 1: a node of THIS document's tree that this peer has (§9.18a: another
    // viewer's route is not its business). One it can have had — ids are never
    // reused — was removed while the frame was on its way.
    const int id = f.value("id").toInt(-1);
    Node* n = m_byId.value(id);
    if (!n || !p->nodes.contains(id)) {
        const bool stale = n ? p->left.contains(id) : id > 0 && id < m_nextId;
        if (!stale)
            violation(p, n ? QStringLiteral("node %1 is not in this viewer's view").arg(id)
                           : QStringLiteral("unknown node %1").arg(id));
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
        p->loc = m_page->router()->locate(href.toString());
        if (p->live) {
            m_page->router()->applyLocation(p->loc);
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
    WuiRouter* router = m_page->router();
    router->applyLocation(router->locate(href.toString()), [this, router, p] {
        if (m_page->isBroadcast())
            broadcast({{"t", "nav"}, {"href", router->href()}, {"replace", false}}, p);
    });
    return true;
}

bool WuiSync::applyBreakpoint(Peer* p, const QJsonValue& index)
{
    WuiViewport* vp = m_page->viewport();
    const double d = index.toDouble(-2);
    if (!index.isDouble() || !(d >= -1 && d < vp->count()) || d != double(int(d))) {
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
        // Unless the browser was told to listen: a Connections that lost its
        // target does not say so.
        if (n->listen.contains(name))
            refreshListen(n);
        else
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
        if (!offers(n, it.value().argNames.at(i), v))
            return;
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

    if (!offers(n, name, v)) {
        settle(n, name);         // an honest browser shows what the device has again
        return;
    }

    const int id = n->id;
    m_applyingNode = n;
    m_applyingProp = name;
    m_actingPeer = p;
    n->el->setProperty(name.toUtf8().constData(), v);
    m_applyingNode = nullptr;
    m_applyingProp.clear();
    m_actingPeer = nullptr;
    if (m_byId.value(id) != n)
        return;                  // the document removed it while handling the change
    // Provenance (§9.1a mechanism 1): the value a peer just wrote is not echoed
    // back to it — the echo is an RTT stale. Every other peer gets it, without an
    // epoch: one viewer's typing is not a server write. What the document made of
    // it (`value = value.trim()`) is one, and goes to the writer, too.
    const QJsonValue now = wireValue(n, name);
    if (now != f.value("value")) {
        settle(n, name);
    } else if (now != n->sent.value(name)) {
        n->sent.insert(name, now);
        sendHolders(n, {{"t", "prop"}, {"id", id}, {"name", name}, {"value", now}}, p);
    }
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
                const QString bare = prop.startsWith(QLatin1String("--")) ? u'x' + prop.mid(2)
                                   : prop.startsWith(u'-') ? prop.mid(1) : prop;
                if (!wuihtml::validName(bare)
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
        if (Node* cn = m_byId.value(c); cn && viewHas(m_renderPath, n, cn))
            renderNode(cn, out);
    if (n->el != m_page)
        out += QStringLiteral("</") + tag + u'>';
}

void WuiSync::dumpFrames(Node* n, int index, QJsonArray& out) const
{
    out.append(insFrame(n, index));
    int held = 0;    // under render()'s projection: the held siblings' index
    for (int c : n->children)
        if (Node* cn = m_byId.value(c); cn && viewHas(m_renderPath, n, cn))
            dumpFrames(cn, held++, out);
}

QVariantMap WuiSync::render(const QString& path)
{
    start();
    Node* root = m_byObj.value(m_page);
    if (!root)
        return {};
    // §9.18a: a per-viewer broadcast page renders THIS location's projection; the
    // document's own path is never touched. Its route is there for the render,
    // and stays until the browser had the time to connect: it adopts the nodes.
    if (!path.isEmpty() && perViewer()) {
        const int id = m_nextHeld++;
        m_held.append({id, path});
        if (m_held.size() > kMaxHeldRoutes)
            m_held.removeFirst();
        refreshLocations();
        QTimer::singleShot(kHoldRouteMs, this, [this, id] {
            if (m_held.removeIf([id](const Held& h) { return h.id == id; }))
                refreshLocations();
        });
        m_renderPath = path;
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
    m_renderPath.clear();
    return out;
}

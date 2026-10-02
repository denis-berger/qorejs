#include "wui-sync.h"
#include "wui-element.h"
#include "wui-page.h"

#include <QFile>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaProperty>
#include <QtDebug>

namespace {

constexpr int kMaxString = 64 * 1024;     // §9.9b rule 5: a form field, not a file upload
constexpr double kRatePerSec = 100;       // §9.9b rule 6: sustained inbound frames/s
constexpr double kRateBurst = 200;
constexpr int kMaxViolations = 20;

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
        out.wire.remove("_doc");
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

WuiSync::WuiSync(WuiPage* page, QObject* channel)
    : QObject(nullptr), m_page(page), m_channel(channel)
{
    const QMetaObject* mo = channel->metaObject();
    for (int i = 0; i < mo->methodCount(); ++i) {
        const QMetaMethod m = mo->method(i);
        if (m.name() == "send" && m.parameterCount() == 1
            && m.methodType() != QMetaMethod::Signal) {
            // The server-side WebSocket wrapper takes a QJSValue; a QML-declared
            // `function send(t)` (a test channel) takes a QVariant.
            const QMetaType pt = m.parameterMetaType(0);
            if (pt == QMetaType::fromType<QString>()) { m_send = m; m_sendArg = 0; }
            else if (pt == QMetaType::fromType<QJSValue>()) { m_send = m; m_sendArg = 1; }
            else if (pt == QMetaType::fromType<QVariant>()) { m_send = m; m_sendArg = 2; }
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
    if (!m_send.isValid())
        qWarning("Wui: Page.channel has no send(text) method — nothing will reach the browser");
    connect(channel, &QObject::destroyed, this, &WuiSync::onChannelClosed);
    m_rateClock.start();
    m_tokens = kRateBurst;
}

WuiSync::~WuiSync()
{
    qDeleteAll(m_byId);
}

void WuiSync::start()
{
    if (m_started || m_closed)
        return;
    m_started = true;
    send({{"t", "schema"}, {"schema", schema().wire}});
    send({{"t", "reset"}});
    insertSubtree(m_page, 0, 0);
    send({{"t", "ready"}});
}

void WuiSync::send(const QJsonObject& frame)
{
    if (m_closed || !m_channel || !m_send.isValid())
        return;
    const QString text = QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact));
    if (m_sendArg == 1)
        m_send.invoke(m_channel, Qt::DirectConnection, Q_ARG(QJSValue, QJSValue(text)));
    else if (m_sendArg == 2)
        m_send.invoke(m_channel, Qt::DirectConnection, Q_ARG(QVariant, QVariant(text)));
    else
        m_send.invoke(m_channel, Qt::DirectConnection, Q_ARG(QString, text));
}

void WuiSync::onChannelClosed()
{
    if (m_closed)
        return;
    m_closed = true;
    emit closed();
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
        const QJsonValue v = wireValue(n, name);
        if (omitDefaults) {
            if (s.def.isValid()) {
                if (v == QJsonValue::fromVariant(s.def)) continue;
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

void WuiSync::insertSubtree(WuiElement* el, int parent, int index)
{
    auto* n = new Node;
    n->id = m_nextId++;
    n->parent = parent;
    n->el = el;
    n->spec = specFor(el->tag());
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
    connect(el, &WuiElement::childElementsChanged, this, &WuiSync::onChildrenChanged);
    connect(el, &QObject::destroyed, this, &WuiSync::onNodeDestroyed);

    QJsonArray listen;
    for (const QString& e : listenedEvents(n)) listen.append(e);
    for (const QString& name : n->spec->propOrder)
        n->sent.insert(name, wireValue(n, name));
    send({{"t", "ins"}, {"id", n->id}, {"parent", parent}, {"index", index},
          {"tag", el->tag()}, {"props", propsOf(n, true)}, {"listen", listen}});

    const QList<WuiElement*>& kids = el->childElements();
    for (int i = 0; i < kids.size(); ++i)
        insertSubtree(kids.at(i), n->id, i);
    // A focus() made before the element reached the browser (a delegate's
    // Component.onCompleted, or before the first dump).
    if (el->takeFocusRequest())
        sendFocus(n);
}

void WuiSync::deliverFocus(WuiElement* el)
{
    Node* n = m_byObj.value(el);
    if (!n || !m_started)
        return;           // kept on the element; insertSubtree sends it
    el->takeFocusRequest();
    sendFocus(n);
}

void WuiSync::sendFocus(Node* n)
{
    send({{"t", "focus"}, {"id", n->id}});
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

void WuiSync::onNotify()
{
    Node* n = m_byObj.value(sender());
    if (!n)
        return;
    const QStringList props = n->propsBySignal.value(senderSignalIndex());
    for (const QString& name : props) {
        const QJsonValue v = wireValue(n, name);
        // Provenance (§9.1a mechanism 1): the value this connection just wrote
        // is not echoed back to it — the echo is an RTT stale. The browser
        // has it, though.
        if (n == m_applyingNode && name == m_applyingProp) {
            n->sent.insert(name, v);
            continue;
        }
        // A NOTIFY that did not change what the browser shows is not news: a
        // re-run row binding (a Repeater reassigning modelData, §6.5.5) or a
        // QML `var` property, which notifies on every assignment.
        auto prev = n->sent.constFind(name);
        if (prev != n->sent.constEnd() && prev.value() == v)
            continue;
        n->sent.insert(name, v);
        QJsonObject f{{"t", "prop"}, {"id", n->id}, {"name", name}, {"value", v}};
        // Every other change to an input-owned property is a deliberate server
        // write (mechanism 2): it gets a new epoch and wins over the client.
        if (n->epoch.contains(name))
            f.insert("epoch", ++n->epoch[name]);
        send(f);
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
        send({{"t", "rm"}, {"id", cid}});
        unregisterSubtree(cid);
    }
    // A simple walk of the new order (plans/wui.md §6.5.6 v1): insert the new,
    // move the misplaced. Correct and O(n); not minimal.
    for (int i = 0; i < now.size(); ++i) {
        Node* cn = m_byObj.value(now.at(i));
        if (!cn) {
            insertSubtree(now.at(i), n->id, i);
            continue;
        }
        if (n->children.value(i) == cn->id)
            continue;
        n->children.removeAll(cn->id);
        n->children.insert(qMin(i, int(n->children.size())), cn->id);
        send({{"t", "mv"}, {"id", cn->id}, {"parent", n->id}, {"index", i}});
    }
}

void WuiSync::onNodeDestroyed(QObject* obj)
{
    Node* n = m_byObj.value(obj);
    if (!n)
        return;      // already dropped through its parent's child-list change
    if (Node* p = m_byId.value(n->parent))
        p->children.removeAll(n->id);
    send({{"t", "rm"}, {"id", n->id}});
    unregisterSubtree(n->id);
}

// ------------------------------------------------------------------ inbound --

void WuiSync::violation(const QString& why)
{
    ++m_violations;
    qWarning("Wui: refused inbound frame — %s", qPrintable(why));
    if (m_violations <= kMaxViolations || m_closed)
        return;
    qWarning("Wui: %d refused frames — closing the connection", m_violations);
    m_closed = true;
    if (m_channel) {
        const int ci = m_channel->metaObject()->indexOfMethod("close(int,QString)");
        if (ci >= 0)
            m_channel->metaObject()->method(ci).invoke(
                m_channel, Qt::DirectConnection, Q_ARG(int, 1008),
                Q_ARG(QString, QStringLiteral("policy violation")));
    }
    emit closed();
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
    if (m_closed || !m_started)
        return;
    // Rule 6: a token bucket. Refilled by elapsed time, so a quiet connection
    // can still burst (a paste, a fast double click).
    m_tokens = qMin(kRateBurst, m_tokens + m_rateClock.restart() * kRatePerSec / 1000.0);
    if (m_tokens < 1) {
        violation(QStringLiteral("rate limit"));
        return;
    }
    m_tokens -= 1;

    if (text.size() > 2 * kMaxString) {
        violation(QStringLiteral("oversized frame"));
        return;
    }
    const QJsonObject f = QJsonDocument::fromJson(text.toUtf8()).object();
    const QString t = f.value("t").toString();
    if (t != "ev" && t != "set") {
        violation(QStringLiteral("unknown frame type '%1'").arg(t.left(32)));
        return;
    }
    // Rule 1: a node of THIS connection's tree, still alive.
    Node* n = m_byId.value(f.value("id").toInt(-1));
    if (!n) {
        violation(QStringLiteral("unknown node %1").arg(f.value("id").toInt(-1)));
        return;
    }
    if (t == "ev")
        handleEvent(n, f);
    else
        handleSet(n, f);
}

void WuiSync::handleEvent(Node* n, const QJsonObject& f)
{
    const QString name = f.value("name").toString();
    auto it = n->spec->events.constFind(name);
    if (it == n->spec->events.constEnd()) {
        violation(QStringLiteral("no event '%1' on <%2>").arg(name.left(32), n->el->tag()));
        return;
    }
    // Rule 2: only an event the document handles. A forged `clicked` for a
    // button with no onClicked has nothing to do and is refused.
    const QMetaMethod sig = findSignal(n->el, name);
    if (!sig.isValid() || !n->el->hasHandler(sig)) {
        violation(QStringLiteral("unhandled event '%1'").arg(name));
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
        violation(QStringLiteral("'%1' takes %2 argument(s)").arg(name).arg(types.size()));
        return;
    }
    QVariantList vals;
    for (int i = 0; i < types.size(); ++i) {
        QVariant v;
        if (!fromWire(args.at(i), types.at(i), &v)) {
            violation(QStringLiteral("'%1' argument %2 is not a %3").arg(name).arg(i).arg(types.at(i)));
            return;
        }
        v.convert(sig.parameterMetaType(i));
        vals << v;
    }
    QVarLengthArray<void*, 8> argv;
    argv.append(nullptr);
    for (QVariant& v : vals)
        argv.append(v.data());
    QMetaObject::metacall(n->el, QMetaObject::InvokeMetaMethod, sig.methodIndex(), argv.data());
}

void WuiSync::handleSet(Node* n, const QJsonObject& f)
{
    const QString name = f.value("name").toString();
    // Rule 4: only an input-owned property — the rest of the tree is the
    // server's, whatever the payload says.
    auto it = n->spec->props.constFind(name);
    if (it == n->spec->props.constEnd() || !it.value().owned) {
        violation(QStringLiteral("'%1' is not client-writable on <%2>").arg(name.left(32), n->el->tag()));
        return;
    }
    QVariant v;
    if (!fromWire(f.value("value"), it.value().type, &v)) {
        violation(QStringLiteral("'%1' is not a %2").arg(name, it.value().type));
        return;
    }
    if (!interactive(n))
        return;
    // Server wins (§9.1a mechanism 2): an edit made before the client saw the
    // server's latest deliberate write is stale — drop it, quietly.
    if (f.value("epoch").toInt(-1) < n->epoch.value(name))
        return;

    m_applyingNode = n;
    m_applyingProp = name;
    n->el->setProperty(name.toUtf8().constData(), v);
    m_applyingNode = nullptr;
    m_applyingProp.clear();
}

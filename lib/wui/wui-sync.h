#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QMetaMethod>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QStringList>
#include <QVector>

class WuiElement;
class WuiPage;

// The tree-sync core (plans/wui.md §8 step 2, §11.2): lives INSIDE the
// document's engine, owned by its Page, and speaks JSON text frames over a
// duck-typed channel (see WuiPage). Vocabulary-neutral in its frames — ids,
// ins/rm/mv/prop down, ev/set up — while the vocabulary itself comes from
// wui-schema.json.
//
// Down:  {t:"schema",schema}  {t:"reset"}  {t:"ready"}
//        {t:"ins",id,parent,index,tag,props,listen}  {t:"rm",id}
//        {t:"mv",id,parent,index}  {t:"prop",id,name,value[,epoch]}
//        {t:"focus",id}
// `mv` is "take it out, then insert it at `index` of `parent`" — same parent
// for a reorder (the keyed Repeater, §6.5.7).
// Up:    {t:"ev",id,name,args}   {t:"set",id,name,value,epoch}
//
// Three §9.1a mechanisms: a client write is applied with the echo to THAT
// connection suppressed (provenance); every server-originated change to an
// input-owned property bumps a per-property epoch and crosses even into a
// focused input (server wins), and a client write carrying an older epoch is
// dropped; discrete input events carry the value as a signal argument.
//
// Inbound is hostile by default (§9.9b): node must exist (1), the event must be
// a schema event the document HANDLES (2), the node and its ancestors must be
// visible and the node not disabled (3), a write must target an input-owned
// property (4), payloads are type-checked and capped (5), and a flood or
// repeated violations close the connection (6).
class WuiSync : public QObject {
    Q_OBJECT
public:
    WuiSync(WuiPage* page, QObject* channel);
    ~WuiSync() override;

    void start();
    void deliverFocus(WuiElement* el);    // WuiElement::focus()

    struct PropSpec {
        QString type;          // string bool int real enum list map var
        bool owned = false;
        QStringList values;    // enum value names, index == QML enum value
        QVariant def;          // default (omitted from ins when equal)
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
    void closed();

private slots:
    void onNotify();
    void onChildrenChanged();
    void onNodeDestroyed(QObject* obj);
    void onMessage(const QString& text);
    void onChannelClosed();

private:
    struct Node {
        int id = 0;
        int parent = 0;
        WuiElement* el = nullptr;
        const TagSpec* spec = nullptr;
        QVector<int> children;                 // the client's order
        QHash<int, QStringList> propsBySignal; // NOTIFY index -> props
        QHash<QString, int> epoch;             // input-owned props only
        QHash<QString, QJsonValue> sent;       // what the browser has, per prop
    };

    void send(const QJsonObject& frame);
    void sendFocus(Node* n);
    void insertSubtree(WuiElement* el, int parent, int index);
    void unregisterSubtree(int id);
    QJsonObject propsOf(Node* n, bool omitDefaults) const;
    QJsonValue wireValue(Node* n, const QString& prop) const;
    QStringList listenedEvents(Node* n) const;
    bool interactive(Node* n) const;
    void violation(const QString& why);
    void handleEvent(Node* n, const QJsonObject& f);
    void handleSet(Node* n, const QJsonObject& f);

    WuiPage* m_page;
    QPointer<QObject> m_channel;
    QMetaMethod m_send;
    int m_sendArg = 0;            // 0 QString, 1 QJSValue, 2 QVariant
    bool m_started = false;
    bool m_closed = false;

    QHash<int, Node*> m_byId;
    QHash<QObject*, Node*> m_byObj;
    int m_nextId = 1;

    // provenance: the (node, prop) a client write is being applied to
    Node* m_applyingNode = nullptr;
    QString m_applyingProp;

    // §9.9b rule 6
    QElapsedTimer m_rateClock;
    double m_tokens = 0;
    int m_violations = 0;
};

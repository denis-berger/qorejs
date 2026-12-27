#include "wui-repeater.h"
#include "wui-element.h"

#include <QQmlContext>

#include <utility>

WuiRepeater::WuiRepeater(QObject* parent) : WuiSlot(parent) {}

WuiRepeater::~WuiRepeater()
{
    // Leave the host's slot list FIRST: from ~QObject on this is no longer a
    // slot, and the host re-expands its slots with qobject_cast.
    if (m_host)
        m_host->dropSlot(this);
    setHost(nullptr);
    // Delegates before their contexts — the reverse would invalidate every
    // binding of a still-living object.
    for (Row& r : m_rows)
        disconnect(r.item, nullptr, this, nullptr);
    for (Row& r : m_rows) {
        delete r.item;
        delete r.ctx;
    }
}

void WuiRepeater::setModel(const QJSValue& m)
{
    // Not deduplicated: the state idiom reassigns, and a fresh array that
    // happens to look the same is still a fresh array to reconcile.
    m_model = m;
    emit modelChanged();
    sync();
}

void WuiRepeater::setKeyField(const QString& k)
{
    if (m_keyField == k)
        return;
    m_keyField = k;
    emit keyFieldChanged();
    m_reset = true;         // keys change meaning: nothing carries over
    sync();
}

void WuiRepeater::setDelegate(QQmlComponent* d)
{
    if (m_delegate == d)
        return;
    m_delegate = d;
    emit delegateChanged();
    m_reset = true;
    sync();
}

QObject* WuiRepeater::itemAt(int index) const
{
    return (index >= 0 && index < m_rows.size()) ? m_rows.at(index).item : nullptr;
}

void WuiRepeater::componentComplete()
{
    m_complete = true;
    sync();
}

void WuiRepeater::clear()
{
    if (m_rows.isEmpty())
        return;
    QList<Row> gone;
    gone.swap(m_rows);
    m_items.clear();
    itemsChanged();
    for (Row& r : gone)
        retire(r.item, r.ctx);
    emit countChanged();
}

void WuiRepeater::itemDestroyed(QObject* obj)
{
    for (qsizetype i = 0; i < m_rows.size(); ++i) {
        if (static_cast<QObject*>(m_rows.at(i).item) != obj)
            continue;
        if (m_rows.at(i).ctx)
            m_rows.at(i).ctx->deleteLater();
        m_rows.removeAt(i);
        m_items.removeAt(i);
        for (qsizetype j = i; j < m_rows.size(); ++j)
            setIndex(m_rows[j], int(j));
        itemsChanged();
        emit countChanged();
        return;
    }
}

bool WuiRepeater::create(Row& row)
{
    QQmlContext* ctx = nullptr;
    WuiElement* el = instantiate(m_delegate,
                                 {{QStringLiteral("modelData"), QVariant::fromValue(row.data)},
                                  {QStringLiteral("index"), row.index}},
                                 &ctx, &row.declared);
    if (!el)
        return false;
    row.item = el;
    row.ctx = ctx;
    return true;
}

void WuiRepeater::setData(Row& row, const QJSValue& data)
{
    // The same object (or an equal primitive): nothing to re-run.
    if (row.data.strictlyEquals(data))
        return;
    row.data = data;
    if (row.declared.contains(QStringLiteral("modelData")))
        row.item->setProperty("modelData", keyed::valueFor(row.item, "modelData", data));
    else
        setName(row.ctx, QStringLiteral("modelData"), QVariant::fromValue(data));
}

void WuiRepeater::setIndex(Row& row, int index)
{
    if (row.index == index)
        return;
    row.index = index;
    if (row.declared.contains(QStringLiteral("index")))
        row.item->setProperty("index", index);
    else
        setName(row.ctx, QStringLiteral("index"), index);
}

void WuiRepeater::sync()
{
    if (!m_complete)
        return;
    // Creating a delegate or re-running a row's bindings can write page state
    // that feeds `model` or `delegate` again; that is applied right after this
    // pass, never in the middle of it.
    if (m_syncing) {
        m_dirty = true;
        return;
    }
    m_syncing = true;
    do {
        m_dirty = false;
        if (std::exchange(m_reset, false))
            clear();
        syncOnce();
    } while (m_dirty);
    m_syncing = false;
}

void WuiRepeater::syncOnce()
{
    const keyed::Entries entries = m_reader.read(m_delegate ? m_model : QJSValue(), m_keyField);
    const QList<QJSValue>& data = entries.data;
    const QStringList& keys = entries.keys;

    // --- reconcile ---------------------------------------------------------
    QStringList oldKeys;
    for (const Row& r : std::as_const(m_rows))
        oldKeys.append(r.key);
    const keyed::Reconciled rec = keyed::reconcile(oldKeys, keys);

    const int oldCount = int(m_rows.size());
    QList<Row> next;
    next.reserve(keys.size());
    for (int i = 0; i < keys.size(); ++i) {
        const int o = rec.source.at(i);
        if (o >= 0) {
            Row row = m_rows.at(o);
            setData(row, data.at(i));
            setIndex(row, i);
            next.append(row);
        } else {
            Row row;
            row.key = keys.at(i);
            row.data = data.at(i);
            row.index = i;
            if (create(row))
                next.append(row);
        }
    }
    QList<Row> gone;
    for (int o : rec.dropped)
        gone.append(m_rows.at(o));

    m_rows = next;
    m_items.clear();
    for (const Row& r : std::as_const(m_rows))
        m_items.append(r.item);
    // ONE child-list change for the whole update: the sync core diffs it
    // into rm / ins / mv frames.
    itemsChanged();
    for (Row& r : gone)
        retire(r.item, r.ctx);

    if (m_rows.size() != oldCount)
        emit countChanged();
}

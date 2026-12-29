#include "wui-repeater.h"
#include "wui-element.h"

#include <QQmlContext>

#include <utility>

WuiRepeater::WuiRepeater(QObject* parent) : WuiSlot(parent) {}

WuiRepeater::~WuiRepeater()
{
    leaveHost();
    // Delegates before their contexts, else the bindings of a living object become invalid.
    for (Row& r : m_rows)
        disconnect(r.item, nullptr, this, nullptr);
    for (Row& r : m_rows) {
        delete r.item;
        delete r.ctx;
    }
}

void WuiRepeater::setModel(const QJSValue& m)
{
    // Not compared: a fresh array that looks the same has to be reconciled all the same.
    m_model = m;
    emit modelChanged();
    update();
}

void WuiRepeater::setKeyField(const QString& k)
{
    if (m_keyField == k)
        return;
    m_keyField = k;
    emit keyFieldChanged();
    m_reset = true;         // keys change meaning: nothing carries over
    update();
}

QObject* WuiRepeater::itemAt(int index) const
{
    return (index >= 0 && index < m_rows.size()) ? m_rows.at(index).item : nullptr;
}

void WuiRepeater::componentComplete()
{
    m_complete = true;
    update();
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

void WuiRepeater::updateOnce()
{
    if (std::exchange(m_reset, false))
        clear();
    const keyed::Entries entries = m_reader.read(m_delegate ? m_model : QJSValue(), m_keyField);
    const QList<QJSValue>& data = entries.data;
    const QStringList& keys = entries.keys;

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
    // ONE child-list change for the whole update.
    itemsChanged();
    for (Row& r : gone)
        retire(r.item, r.ctx);

    if (m_rows.size() != oldCount)
        emit countChanged();
}

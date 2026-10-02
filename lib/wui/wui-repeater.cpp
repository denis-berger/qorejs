#include "wui-repeater.h"
#include "wui-element.h"
#include "wui-reconcile.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QSet>
#include <QtDebug>

WuiRepeater::WuiRepeater(QObject* parent) : QObject(parent) {}

WuiRepeater::~WuiRepeater()
{
    // Leave the host's slot list FIRST: from ~QObject on this is no longer a
    // WuiRepeater, and the host re-expands its slots with qobject_cast.
    if (m_host)
        m_host->dropRepeater(this);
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
    // Keys change meaning: nothing carries over.
    clear();
    sync();
}

void WuiRepeater::setDelegate(QQmlComponent* d)
{
    if (m_delegate == d)
        return;
    m_delegate = d;
    emit delegateChanged();
    clear();
    sync();
}

void WuiRepeater::setHost(WuiElement* host)
{
    m_host = host;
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
    if (m_host)
        m_host->rebuildChildren();
    for (Row& r : gone)
        destroyRow(r);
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
        if (m_host)
            m_host->rebuildChildren();
        emit countChanged();
        return;
    }
}

void WuiRepeater::destroyRow(Row& row)
{
    // Deferred: the row is often removed from inside its OWN handler
    // (`Button { onClicked: page.remove(modelData.id) }`), and deleting an
    // object whose signal is mid-emission crashes. It is already out of the
    // host's child list, so the browser has its `rm`.
    if (row.item) {
        disconnect(row.item, &QObject::destroyed, this, &WuiRepeater::itemDestroyed);
        row.item->m_parentElement = nullptr;
        row.item->deleteLater();
    }
    if (row.ctx)
        row.ctx->deleteLater();    // posted after the item, so deleted after it
}

bool WuiRepeater::create(Row& row)
{
    QQmlContext* parentCtx = m_delegate->creationContext();
    if (!parentCtx)
        parentCtx = qmlContext(this);
    if (!parentCtx)
        return false;
    auto* ctx = new QQmlContext(parentCtx, this);
    ctx->setContextProperty(QStringLiteral("modelData"), QVariant::fromValue(row.data));
    ctx->setContextProperty(QStringLiteral("index"), row.index);

    QObject* obj = m_delegate->beginCreate(ctx);
    if (!obj) {
        qWarning().noquote() << "Wui: Repeater delegate failed:" << m_delegate->errorString();
        delete ctx;
        return false;
    }
    QVariantMap init;
    row.dataProp = obj->metaObject()->indexOfProperty("modelData") >= 0;
    row.indexProp = obj->metaObject()->indexOfProperty("index") >= 0;
    if (row.dataProp)
        init.insert(QStringLiteral("modelData"), QVariant::fromValue(row.data));
    if (row.indexProp)
        init.insert(QStringLiteral("index"), row.index);
    if (!init.isEmpty())
        m_delegate->setInitialProperties(obj, init);
    m_delegate->completeCreate();

    auto* el = qobject_cast<WuiElement*>(obj);
    if (!el) {
        qWarning("Wui: a Repeater delegate must be a Wui element (Li, Div, …), not %s",
                 obj->metaObject()->className());
        delete obj;
        delete ctx;
        return false;
    }
    QQmlEngine::setObjectOwnership(el, QQmlEngine::CppOwnership);
    el->setParent(this);
    // CppOwnership makes a QML `destroy()` of a delegate refused (as with
    // QtQuick's Repeater); a C++ delete still takes the row with it rather
    // than leaving a dangling item behind.
    connect(el, &QObject::destroyed, this, &WuiRepeater::itemDestroyed);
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
    if (row.dataProp)
        row.item->setProperty("modelData", QVariant::fromValue(data));
    else
        row.ctx->setContextProperty(QStringLiteral("modelData"), QVariant::fromValue(data));
}

void WuiRepeater::setIndex(Row& row, int index)
{
    if (row.index == index)
        return;
    row.index = index;
    if (row.indexProp)
        row.item->setProperty("index", index);
    else
        row.ctx->setContextProperty(QStringLiteral("index"), index);
}

void WuiRepeater::sync()
{
    if (!m_complete)
        return;
    // Creating a delegate or re-running a row's bindings can write page state
    // that feeds `model` again; that reassignment is applied right after this
    // pass, never in the middle of it.
    if (m_syncing) {
        m_dirty = true;
        return;
    }
    m_syncing = true;
    do {
        m_dirty = false;
        syncOnce();
    } while (m_dirty);
    m_syncing = false;
}

void WuiRepeater::syncOnce()
{
    // --- the new rows: data + key, duplicates resolved (§6.5.4: last wins) --
    QList<QJSValue> data;
    if (m_delegate && !m_model.isNull() && !m_model.isUndefined()) {
        if (m_model.isNumber()) {
            const int n = qMax(0, m_model.toInt());
            for (int i = 0; i < n; ++i)
                data.append(QJSValue(i));
        } else if (!m_model.isString() && m_model.property(QStringLiteral("length")).isNumber()) {
            // A JS array, or a sequence from C++ (QStringList, QVariantList).
            const int n = m_model.property(QStringLiteral("length")).toInt();
            for (int i = 0; i < n; ++i)
                data.append(m_model.property(quint32(i)));
        } else {
            qWarning("Wui: Repeater.model must be an array or a count");
        }
    }
    QStringList keys;
    keys.reserve(data.size());
    for (int i = 0; i < data.size(); ++i) {
        QString k;
        if (m_keyField.isEmpty()) {
            k = QString::number(i);
        } else {
            const QJSValue v = data.at(i).isObject() ? data.at(i).property(m_keyField) : QJSValue();
            if (v.isUndefined() || v.isNull()) {
                if (!m_warnedNoKey) {
                    m_warnedNoKey = true;
                    qWarning("Wui: Repeater row %d has no '%s' — matched by position",
                             i, qPrintable(m_keyField));
                }
                k = QStringLiteral("\x01#") + QString::number(i);
            } else {
                k = v.toString();
            }
        }
        keys.append(k);
    }
    QSet<QString> seen;
    for (int i = keys.size() - 1; i >= 0; --i) {
        if (!seen.contains(keys.at(i))) {
            seen.insert(keys.at(i));
            continue;
        }
        if (!m_warnedDuplicate) {
            m_warnedDuplicate = true;
            qWarning("Wui: Repeater key '%s' appears twice — the last row wins",
                     qPrintable(keys.at(i)));
        }
        keys.removeAt(i);
        data.removeAt(i);
    }

    // --- reconcile ---------------------------------------------------------
    QStringList oldKeys;
    for (const Row& r : std::as_const(m_rows))
        oldKeys.append(r.key);
    const wui::Reconciled rec = wui::reconcile(oldKeys, keys);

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
    if (m_host)
        m_host->rebuildChildren();
    for (Row& r : gone)
        destroyRow(r);

    if (m_rows.size() != oldCount)
        emit countChanged();
}

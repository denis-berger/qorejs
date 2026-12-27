#include "tui-repeater.h"

#include "js-hold.h"
#include "tui-screen-base.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <yoga/Yoga.h>

#include <utility>

// -----------------------------------------------------------------------------

void TuiRepeaterRow::update(int index, const QJSValue& data)
{
    const bool moved = m_index != index;
    // The same object, or an equal primitive: nothing to run again.
    const bool other = !m_data.strictlyEquals(data);
    m_index = index;
    m_data = data;
    if (moved)
        emit indexChanged();
    if (other)
        emit modelDataChanged();
}

// -----------------------------------------------------------------------------

TuiRepeater::TuiRepeater(QObject* parent)
    : TuiItem(parent)
{
    setVisible(false);
}

// -----------------------------------------------------------------------------

TuiRepeater::~TuiRepeater()
{
    retire(std::exchange(m_rows, {}));
}

// -----------------------------------------------------------------------------

int TuiRepeater::count() const
{
    return m_rows.size();
}

// -----------------------------------------------------------------------------

QJSValue TuiRepeater::model() const
{
    return m_model;
}

// -----------------------------------------------------------------------------

QString TuiRepeater::keyField() const
{
    return m_keyField;
}

// -----------------------------------------------------------------------------

QQmlComponent* TuiRepeater::delegate() const
{
    return m_delegate;
}

// -----------------------------------------------------------------------------

void TuiRepeater::setModel(const QJSValue& m)
{
    // A count has no fraction (`screen.height / 2`), and the same one changes nothing. An
    // array is looked through each time.
    const bool count = m.isNumber();
    const QJSValue model = count ? QJSValue(m.toInt()) : m;
    if (count && m_model.strictlyEquals(model))
        return;
    const bool anew = count || m_model.isNumber();
    m_model = model;
    emit modelChanged();
    changed(anew);
}

// -----------------------------------------------------------------------------

void TuiRepeater::setKeyField(const QString& field)
{
    if (m_keyField == field)
        return;
    m_keyField = field;
    emit keyFieldChanged();
    changed(true);
}

// -----------------------------------------------------------------------------

void TuiRepeater::setDelegate(QQmlComponent* d)
{
    if (m_delegate == d)
        return;
    m_delegate = d;
    m_delegateHold = tui::holdForScript(this, d);
    emit delegateChanged();
    changed(true);
}

// -----------------------------------------------------------------------------

void TuiRepeater::componentComplete()
{
    TuiItem::componentComplete();
    changed(true);
}

// -----------------------------------------------------------------------------

// Take the bindings off `object` and off what is in it: writing a property
// through QQmlProperty does that, also with the value it has.
static void dropBindings(QObject* object)
{
    const QMetaObject* mo = object->metaObject();
    for (int i = 0; i < mo->propertyCount(); ++i) {
        const QMetaProperty property = mo->property(i);
        if (property.isWritable())
            QQmlProperty(object, QString::fromLatin1(property.name()))
                .write(property.read(object));
    }
    for (QObject* child : object->children())
        dropBindings(child);
}

// -----------------------------------------------------------------------------

void TuiRepeater::retire(const QVector<Row>& rows)
{
    // Out of the tree now, but deleted later: it is often a handler of a delegate
    // that changes the model, and Qt aborts the process over an object deleted in
    // its own handler. The bindings of a delegate must not run any more, though:
    // the data they read is often gone already. They go with the context. The one
    // delegate whose handler runs keeps it, for the rest of that handler.
    TuiScreenBase* screen = findScreen();
    for (const Row& row : rows) {
        if (!row.object)
            continue;
        auto* item = qobject_cast<TuiItem*>(row.object.data());
        const bool inHandler = item && screen && screen->isDispatchingTo(item);
        if (item) {
            if (TuiItem* container = item->m_parentItem)
                container->unlinkChild(item);
            item->setVisible(false);
        }
        if (inHandler)
            dropBindings(row.object);
        else
            delete row.context;
        if (row.object)
            row.object->deleteLater();
    }
}

// -----------------------------------------------------------------------------

static bool declares(const QObject* delegate, const char* property)
{
    return delegate->metaObject()->indexOfProperty(property) >= 0;
}

// -----------------------------------------------------------------------------

TuiRepeater::Row TuiRepeater::create(const QString& key, int index, const QJSValue& data,
                                     TuiItem* container, int at)
{
    auto* ctx = new QQmlContext(tui::contextFor(m_delegate, this));
    auto* names = new TuiRepeaterRow(index, data);
    ctx->setContextObject(names);

    QObject* obj = m_delegate->beginCreate(ctx);
    if (!obj) {
        delete ctx;
        delete names;
        return {key, {}, {}, {}};
    }
    ctx->setParent(obj);
    names->setParent(obj);

    obj->setParent(container);
    QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
    if (auto* item = qobject_cast<TuiItem*>(obj))
        container->insertChild(at, item);

    // Those the delegate declares itself, `required property var modelData`.
    QVariantMap declared;
    if (declares(obj, "index"))
        declared.insert(QStringLiteral("index"), index);
    if (declares(obj, "modelData"))
        declared.insert(QStringLiteral("modelData"), keyed::valueFor(obj, "modelData", data));
    if (!declared.isEmpty())
        m_delegate->setInitialProperties(obj, declared);
    const Row row{key, obj, ctx, names};
    m_rows.append(row);
    m_delegate->completeCreate();
    return row;
}

// -----------------------------------------------------------------------------

void TuiRepeater::changed(bool anew)
{
    m_anew = m_anew || anew;
    if (m_complete)
        sync();
}

// -----------------------------------------------------------------------------

void TuiRepeater::sync()
{
    // A delegate may change the model while it is created. A component makes one
    // object at a time, so this waits.
    if (m_syncing) {
        m_syncAgain = true;
        return;
    }
    TuiItem* container = m_parentItem;
    if (!container || !m_delegate)
        return;

    m_syncing = true;
    TuiScreenBase* screen = findScreen();
    int focused = -1;
    for (int i = 0; screen && i < m_rows.size(); ++i) {
        auto* item = qobject_cast<TuiItem*>(m_rows.at(i).object.data());
        const int position = item ? screen->focusPositionIn(item) : -1;
        if (position >= 0) {
            m_focusRow = focused = i;
            m_focusPosition = position;
        }
    }

    const QVector<Row> old = std::exchange(m_rows, {});
    const keyed::Entries entries = m_reader.read(m_model, m_keyField);
    QStringList oldKeys;
    if (!std::exchange(m_anew, false))
        for (const Row& row : old)
            oldKeys.append(row.key);
    const keyed::Reconciled rec = keyed::reconcile(oldKeys, entries.keys);

    // First those that go: what the others read next may lead to their data.
    QVector<Row> gone;
    if (oldKeys.isEmpty())
        gone = old;
    for (int o : rec.dropped)
        gone.append(old.at(o));
    if (focused >= 0 && rec.source.contains(focused))
        m_focusRow = -1;                // it stays, and so does the focus in it
    retire(gone);

    int at = container->m_children.indexOf(this) + 1;
    for (int i = 0; i < entries.keys.size(); ++i) {
        const int o = rec.source.at(i);
        const QJSValue& data = entries.data.at(i);
        if (o < 0 && m_syncAgain)
            continue;                   // the next round makes it
        Row row = o < 0 ? create(entries.keys.at(i), i, data, container, at) : old.at(o);
        auto* item = qobject_cast<TuiItem*>(row.object.data());
        if (o >= 0) {
            m_rows.append(row);
            if (item && container->m_children.value(at) != item)
                container->insertChild(at, item);
            if (row.object && declares(row.object, "index"))
                row.object->setProperty("index", i);
            if (row.object && declares(row.object, "modelData"))
                row.object->setProperty("modelData",
                                        keyed::valueFor(row.object, "modelData", data));
            if (row.names)
                row.names->update(i, data);
        }
        if (item)
            ++at;
    }
    m_syncing = false;
    if (screen && !m_syncAgain && m_focusRow >= 0) {
        const int i = qMin(std::exchange(m_focusRow, -1), int(m_rows.size()) - 1);
        if (auto* item = i < 0 ? nullptr : qobject_cast<TuiItem*>(m_rows.at(i).object.data()))
            screen->focusPosition(item, m_focusPosition);
    }

    container->scheduleLayout();
    if (m_rows.size() != old.size())
        emit countChanged();
    if (std::exchange(m_syncAgain, false))
        QMetaObject::invokeMethod(this, &TuiRepeater::sync, Qt::QueuedConnection);
}

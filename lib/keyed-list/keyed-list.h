#pragma once

#include <QHash>
#include <QJSValue>
#include <QList>
#include <QMetaProperty>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariant>
#include <QtDebug>

// The list of a Repeater (Tui and Wui): from its `model` to entries with a key each, and
// from old and new keys to what happens to the rows (plans/020-wui.md §6.5,
// plans/done/032-repeater-keeps-delegates.md).
namespace keyed {

struct Entries {
    QList<QJSValue> data;
    QStringList     keys;       // as many as `data`, each one once
};

// Reads the model of one Repeater; it warns once about each kind of mistake.
class Reader {
public:
    // `module` begins the warnings: "Wui".
    explicit Reader(const char* module) : m_module(module) {}

    // `model` is a count, whose entries are 0, 1, ..., or an array. `keyField` names the
    // field of an entry that is its key; without one, or for an entry that does not have it,
    // the key is the position.
    Entries read(const QJSValue& model, const QString& keyField)
    {
        Entries out;
        if (model.isNumber()) {
            const int n = qMax(0, model.toInt());
            for (int i = 0; i < n; ++i)
                out.data.append(QJSValue(i));
        } else if (!model.isNull() && !model.isUndefined()) {
            // A JS array, or a sequence from C++ (QStringList, QVariantList).
            const QJSValue length = model.isString()
                ? QJSValue() : model.property(QStringLiteral("length"));
            if (length.isNumber()) {
                const int n = length.toInt();
                for (int i = 0; i < n; ++i)
                    out.data.append(model.property(quint32(i)));
            } else {
                qWarning("%s: Repeater.model must be an array or a count", m_module);
            }
        }

        out.keys.reserve(out.data.size());
        for (int i = 0; i < out.data.size(); ++i)
            out.keys.append(keyField.isEmpty() ? QString::number(i)
                                               : keyOf(out.data.at(i), keyField, i));
        dropDuplicates(&out);
        return out;
    }

private:
    QString keyOf(const QJSValue& entry, const QString& keyField, int position)
    {
        const QJSValue v = entry.isObject() ? entry.property(keyField) : QJSValue();
        if (!v.isUndefined() && !v.isNull())
            return v.toString();
        if (!m_warnedNoKey) {
            m_warnedNoKey = true;
            qWarning("%s: Repeater row %d has no '%s' — matched by position",
                     m_module, position, qPrintable(keyField));
        }
        return QStringLiteral("\x01#") + QString::number(position);
    }

    // The last entry with a key wins.
    void dropDuplicates(Entries* e)
    {
        QSet<QString> seen;
        for (qsizetype i = e->keys.size() - 1; i >= 0; --i) {
            if (!seen.contains(e->keys.at(i))) {
                seen.insert(e->keys.at(i));
                continue;
            }
            if (!m_warnedDuplicate) {
                m_warnedDuplicate = true;
                qWarning("%s: Repeater key '%s' appears twice — the last row wins",
                         m_module, qPrintable(e->keys.at(i)));
            }
            e->keys.removeAt(i);
            e->data.removeAt(i);
        }
    }

    const char* m_module;
    bool        m_warnedNoKey = false;
    bool        m_warnedDuplicate = false;
};

// -----------------------------------------------------------------------------

// `value` as the property `name` of `delegate` takes it: one with a type of its own, as
// `required property string modelData`, does not take a QJSValue.
inline QVariant valueFor(const QObject* delegate, const char* name, const QJSValue& value)
{
    const QMetaObject* mo = delegate->metaObject();
    const QMetaType type = mo->property(mo->indexOfProperty(name)).metaType();
    const bool any = type == QMetaType::fromType<QVariant>()
        || type == QMetaType::fromType<QJSValue>();
    return any ? QVariant::fromValue(value) : value.toVariant();
}

// -----------------------------------------------------------------------------

struct Reconciled {
    QList<int> source;      // per new row: the old row it continues, or -1 (create)
    QList<int> dropped;     // old rows without a new one (destroy), ascending
};

// Neither list has a key twice. Moves are not listed: they are the kept rows whose old
// index is another one.
inline Reconciled reconcile(const QStringList& oldKeys, const QStringList& newKeys)
{
    QHash<QString, int> oldAt;
    oldAt.reserve(oldKeys.size());
    for (int i = 0; i < oldKeys.size(); ++i)
        oldAt.insert(oldKeys.at(i), i);

    Reconciled r;
    r.source.reserve(newKeys.size());
    QList<bool> kept(oldKeys.size(), false);
    for (const QString& k : newKeys) {
        const int o = oldAt.value(k, -1);
        if (o >= 0 && !kept.at(o)) {
            kept[o] = true;
            r.source.append(o);
        } else {
            r.source.append(-1);
        }
    }
    for (int i = 0; i < oldKeys.size(); ++i)
        if (!kept.at(i))
            r.dropped.append(i);
    return r;
}

} // namespace keyed

#pragma once

#include <QHash>
#include <QStringList>
#include <QVector>

// Keyed list reconciliation (plans/020-wui.md §6.5) as a pure function: old keys +
// new keys -> which old row each new row continues, and which old rows die.
// Kept free of Repeater, QML and the wire so a TuiRepeater backport is an
// extraction, not a rewrite (§6.5.9).
//
// Moves are implied by `source` (a kept row whose old index differs) and are
// not listed: the sync core diffs the parent's child list and emits the moves
// itself (a simple walk, §6.5.6).
//
// `newKeys` must be duplicate-free — the caller resolves duplicates first
// (§6.5.4: warn, last wins).
namespace wui {

struct Reconciled {
    QVector<int> source;     // per new index: the old index it continues, or -1 (create)
    QVector<int> dropped;    // old indices with no new row (destroy), ascending
};

inline Reconciled reconcile(const QStringList& oldKeys, const QStringList& newKeys)
{
    QHash<QString, int> oldAt;
    oldAt.reserve(oldKeys.size());
    for (int i = 0; i < oldKeys.size(); ++i)
        oldAt.insert(oldKeys.at(i), i);

    Reconciled r;
    r.source.reserve(newKeys.size());
    QVector<bool> kept(oldKeys.size(), false);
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

} // namespace wui

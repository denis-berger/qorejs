#pragma once

#include "wui-slot.h"

#include <QJSValue>
#include <QQmlComponent>

class QQmlContext;
class WuiElement;

// A keyed list of delegates (plans/020-wui.md §5.3, §6.5): `model` + `delegate`,
// placed among its parent element's children where it is declared. Not a node
// itself — the browser never sees a Repeater, only the delegates in its slot.
//
// The state idiom reassigns arrays (`todos = todos.concat(x)`), so every change
// hands this a FRESH array. With `keyField` set, rows are matched by that field
// across arrays: a surviving row keeps its delegate (and so its browser DOM
// node, focus, caret, per-row state), a moved row is moved, and only true
// insertions/removals create or destroy anything. Without `keyField`, rows are
// matched by position — right for append/truncate, wrong for reorder or a
// mid-list insert (React's default and its trap).
//
// Delegates see `modelData` and `index` — as context properties, or, when the
// delegate declares a property of that name (`required property var
// modelData`), through it. A surviving row whose array entry is the SAME
// object (`todos.map(t => t.id === id ? changed : t)` keeps the others) is not
// touched at all; a changed entry is reassigned whole and the row's bindings
// re-run (§6.5.5) — the sync core sends only values that actually changed.
class WuiRepeater : public WuiSlot {
    Q_OBJECT
    QML_NAMED_ELEMENT(Repeater)

    Q_PROPERTY(QJSValue model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QString keyField READ keyField WRITE setKeyField NOTIFY keyFieldChanged)
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit WuiRepeater(QObject* parent = nullptr);
    ~WuiRepeater() override;

    QJSValue model() const { return m_model; }
    void setModel(const QJSValue& m);
    QString keyField() const { return m_keyField; }
    void setKeyField(const QString& k);
    QQmlComponent* delegate() const { return m_delegate; }
    void setDelegate(QQmlComponent* d);
    int count() const { return int(m_rows.size()); }

    Q_INVOKABLE QObject* itemAt(int index) const;

    void componentComplete() override;

signals:
    void modelChanged();
    void keyFieldChanged();
    void delegateChanged();
    void countChanged();

private:
    struct Row {
        QString key;
        QJSValue data;
        int index = 0;
        WuiElement* item = nullptr;
        QQmlContext* ctx = nullptr;
        QSet<QString> declared;    // `modelData`/`index` the delegate declares itself
    };

    void sync();
    void syncOnce();
    void clear();
    bool create(Row& row);
    void setData(Row& row, const QJSValue& data);
    void setIndex(Row& row, int index);
    void itemDestroyed(QObject* obj) override;

    QJSValue m_model;
    QString m_keyField;
    QPointer<QQmlComponent> m_delegate;
    QList<Row> m_rows;
    bool m_complete = false;
    bool m_syncing = false;
    bool m_dirty = false;
    bool m_reset = false;          // every row is to be created anew
    bool m_warnedDuplicate = false;
    bool m_warnedNoKey = false;
};

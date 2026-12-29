#pragma once

#include "keyed-list.h"
#include "wui-slot.h"

#include <QJSValue>
#include <QQmlComponent>

class QQmlContext;
class WuiElement;

// A keyed list of delegates: `model` + `delegate`, placed among its parent's children where it is
// declared. Not a node: the browser sees only the delegates.
//
// With `keyField` rows are matched by that field across arrays: one that survives keeps its delegate,
// and with it the DOM node, the focus and per-row state; one that moved is moved. Without it they are
// matched by position, which is right for append and truncate only.
//
// Delegates see `modelData` and `index` as context properties, or through a property of that name
// they declare themselves (`required property var modelData`). A row whose entry is the SAME object
// is not touched; a changed entry is reassigned whole, and the row's bindings run again.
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
    keyed::Reader m_reader{"Wui"};
};

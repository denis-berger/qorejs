#pragma once

#include "keyed-list.h"
#include "tui-item.h"

#include <QJSValue>
#include <QPointer>
#include <QQmlComponent>
#include <QVector>

// What a delegate sees as `index` and `modelData`. An object and not context properties:
// Qt crashes in a Component.onDestruction that reads one of those.
class TuiRepeaterRow : public QObject {
    Q_OBJECT
    Q_PROPERTY(int index READ index NOTIFY indexChanged)
    Q_PROPERTY(QJSValue modelData READ modelData NOTIFY modelDataChanged)

public:
    TuiRepeaterRow(int index, const QJSValue& data) : m_index(index), m_data(data) {}
    int index() const { return m_index; }
    QJSValue modelData() const { return m_data; }
    // Both are set before either signal: a binding may read the two.
    void update(int index, const QJSValue& data);

signals:
    void indexChanged();
    void modelDataChanged();

private:
    int      m_index;
    QJSValue m_data;
};

// One delegate per entry of `model`, after this item in the parent. A number is a count, and
// every other one makes all delegates anew, as in QtQuick: nobody knows which row went. With
// an array a delegate stays as long as its entry is there, wherever that moves to; which
// entry is which says `keyField`, or the position (keyed-list.h, the rules are those of Wui).
class TuiRepeater : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Repeater)

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QJSValue model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QString keyField READ keyField WRITE setKeyField NOTIFY keyFieldChanged)
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit TuiRepeater(QObject* parent = nullptr);
    ~TuiRepeater() override;

    int count() const;
    QJSValue model() const;
    void setModel(const QJSValue& m);
    QString keyField() const;
    void setKeyField(const QString& field);
    QQmlComponent* delegate() const;
    void setDelegate(QQmlComponent* d);

    void componentComplete() override;

signals:
    void countChanged();
    void modelChanged();
    void keyFieldChanged();
    void delegateChanged();

private:
    struct Row {
        QString                  key;
        QPointer<QObject>        object;
        QPointer<QQmlContext>    context;
        QPointer<TuiRepeaterRow> names;
    };

    void changed(bool anew);
    void sync();
    Row  create(const QString& key, int index, const QJSValue& data, TuiItem* container, int at);
    void retire(const QVector<Row>& rows);

    QJSValue m_model{0};
    QString m_keyField;
    keyed::Reader m_reader{"Tui"};
    QPointer<QQmlComponent> m_delegate;
    QJSValue m_delegateHold;             // see js-hold.h
    QVector<Row> m_rows;
    bool m_anew = false;                 // no row stays
    bool m_syncing = false;
    bool m_syncAgain = false;            // asked for while m_syncing
    // Which row had the focus, and which item in it: when the row goes, the one that takes
    // its place gets it.
    int m_focusRow = -1;
    int m_focusPosition = -1;
};

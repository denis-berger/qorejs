#pragma once

#include "tui-item.h"

#include <QJSValue>
#include <QPointer>
#include <QQmlComponent>
#include <QVector>

// What a delegate sees as `index`. An object and not a context property: Qt
// crashes in a Component.onDestruction that reads one of those.
class TuiRepeaterIndex : public QObject {
    Q_OBJECT
    Q_PROPERTY(int index READ index CONSTANT)

public:
    explicit TuiRepeaterIndex(int index) : m_index(index) {}
    int index() const { return m_index; }

private:
    int m_index;
};

class TuiRepeater : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Repeater)

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit TuiRepeater(QObject* parent = nullptr);
    ~TuiRepeater() override;

    int count() const;
    int model() const;
    void setModel(int m);
    QQmlComponent* delegate() const;
    void setDelegate(QQmlComponent* d);

    void componentComplete() override;

signals:
    void countChanged();
    void modelChanged();
    void delegateChanged();

private:
    void regenerate();
    void clearDelegates();

    struct Instance {
        QPointer<QObject>     object;
        QPointer<QQmlContext> context;
    };

    int m_model = 0;
    QPointer<QQmlComponent> m_delegate;
    QJSValue m_delegateHold;             // see js-hold.h
    QVector<Instance> m_delegates;
    bool m_regenerating = false;
    bool m_regenAgain = false;           // asked for while m_regenerating
    // Which delegate had the focus, and which item in it: it gets it back.
    int m_focusDelegate = -1;
    int m_focusPosition = -1;
};

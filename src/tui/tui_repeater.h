#pragma once

#include "tui_item.h"

#include <QQmlComponent>
#include <QVector>

class TuiRepeater : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Repeater)

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_CLASSINFO("DefaultProperty", "delegate")

public:
    explicit TuiRepeater(QObject* parent = nullptr);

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
    void removeOldDelegatesFromContainer();
    void clearDelegates();

    int m_model = 0;
    QQmlComponent* m_delegate = nullptr;
    TuiItem* m_container = nullptr;
    int m_ownIndex = -1;
    QVector<QObject*> m_delegates;
    bool m_regenPending = false;
};

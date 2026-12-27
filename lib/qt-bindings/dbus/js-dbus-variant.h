#pragma once

#include <QJSValue>
#include <QObject>
#include <QtQmlIntegration>

// A value with the D-Bus type it is sent as, for the places where the receiver sees the
// type: inside a variant. `new QDBusVariant(2, "y")`, in QML `new DBusVariant(2, "y")`.
// Qt's class has no second argument; it is here because a JS number has no type.
//
// It is only looked at when it is sent (dbus-marshal.cpp). An error is thrown there,
// where it can name the argument and the key: a constructor cannot throw.
class JsDBusVariant : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DBusVariant)

public:
    // `type`: one complete D-Bus type; without it the value has its natural one.
    Q_INVOKABLE explicit JsDBusVariant(const QJSValue& value, const QJSValue& type = QJSValue())
        : m_value(value)
        , m_type(type.isUndefined() || type.isNull() ? QString() : type.toString())
    {}
    // QML takes what can be made from one temporary QJSValue for a value type, and copies it.
    explicit JsDBusVariant(QJSValue&&) = delete;
    // For QML, which warns at every `new` of a type it cannot create itself.
    explicit JsDBusVariant(QObject* parent = nullptr) : QObject(parent) {}

    Q_INVOKABLE QJSValue variant() const { return m_value; }
    Q_INVOKABLE QString  signature() const { return m_type; }

private:
    const QJSValue m_value;
    const QString  m_type;
};

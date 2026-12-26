#pragma once

#include <QObject>
#include <QJSValue>

class QLoggingCategory;

// `Log.get(name)`. Level methods check the category first, so a disabled level
// costs no formatting, and a lazy first arg (a function returning a string or
// array) is never called.
//
// Q_INVOKABLE can't be variadic: the defaulted QJSValue params become a moc
// overload set (quirk #11). Up to four args, each as String() makes it, space-joined.
class Logger : public QObject {
    Q_OBJECT

    // Stands for an argument that was not given: known by its address, since an
    // undefined may well be one that was.
    static const QJSValue& omitted();

public:
    explicit Logger(QLoggingCategory* cat, QObject* parent = nullptr);

    // Cached per thread, freed with it: a worker's engine must not share an object
    // with the main one.
    static Logger* forName(const QString& name);

    Q_INVOKABLE void dbg(const QJSValue& a, const QJSValue& b = omitted(),
                         const QJSValue& c = omitted(), const QJSValue& d = omitted());
    Q_INVOKABLE void inf(const QJSValue& a, const QJSValue& b = omitted(),
                         const QJSValue& c = omitted(), const QJSValue& d = omitted());
    Q_INVOKABLE void wrn(const QJSValue& a, const QJSValue& b = omitted(),
                         const QJSValue& c = omitted(), const QJSValue& d = omitted());
    Q_INVOKABLE void err(const QJSValue& a, const QJSValue& b = omitted(),
                         const QJSValue& c = omitted(), const QJSValue& d = omitted());

    // 16 bytes/line: offset | hex | ASCII. Gated like the level methods: the
    // buffer isn't read when disabled. `level` defaults to "dbg"; an unknown one is
    // a TypeError. `buf`: Array, typed array of bytes, ArrayBuffer, or string (UTF-8);
    // it ends at the first item that is no byte. `label` is a QJSValue
    // because Qt 6.12 turns null into "null" for a QString param (quirk #40).
    Q_INVOKABLE void hexdump(const QJSValue& label, const QJSValue& buf,
                             const QString& level = {});

private:
    void emitAt(QtMsgType type, bool enabled, const QJSValue& a,
                const QJSValue& b, const QJSValue& c, const QJSValue& d);
    static QString joinArgs(const QJSValue& a, const QJSValue& b,
                            const QJSValue& c, const QJSValue& d);

    QLoggingCategory* m_cat;
};

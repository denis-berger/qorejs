#pragma once

#include <QObject>
#include <QJSValue>

class QLoggingCategory;

// `Log.get(name)`. Level methods check the category first, so a disabled level
// costs no formatting, and a lazy first arg (a function returning a string or
// array) is never called.
//
// Q_INVOKABLE can't be variadic: the defaulted QJSValue params become a moc
// overload set (quirk #11). Up to four args, space-joined like console.*.
class Logger : public QObject {
    Q_OBJECT
public:
    explicit Logger(QLoggingCategory* cat, QObject* parent = nullptr);

    // Cached process-wide, never freed. Owned by the creating thread — create
    // on the host thread.
    static Logger* forName(const QString& name);

    Q_INVOKABLE void dbg(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});
    Q_INVOKABLE void inf(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});
    Q_INVOKABLE void wrn(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});
    Q_INVOKABLE void err(const QJSValue& a, const QJSValue& b = {},
                         const QJSValue& c = {}, const QJSValue& d = {});

    // 16 bytes/line: offset | hex | ASCII. Gated like the level methods: the
    // buffer isn't read when disabled. `level` defaults to "dbg". `buf`:
    // Array/Uint8Array, ArrayBuffer, or string (UTF-8). `label` is a QJSValue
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

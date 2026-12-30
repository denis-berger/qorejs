#pragma once

#include <QObject>
#include <QJSValue>

class QLoggingCategory;

// `Log.get(name)`. For a level that is off nothing is formatted, and a function given as first argument
// (it returns a string or an array) is not called. Up to four arguments, each as String() makes it,
// with spaces: a Q_INVOKABLE cannot be variadic (quirk #11).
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

    // 16 bytes per line: offset, hex, ASCII. `buf` is an Array, a typed array of bytes, an ArrayBuffer
    // or a string (as UTF-8), and ends at the first item that is no byte. `level` is "dbg" by default,
    // an unknown one a TypeError. `label` is no QString: Qt 6.12 makes "null" of a null there
    // (quirk #40).
    Q_INVOKABLE void hexdump(const QJSValue& label, const QJSValue& buf,
                             const QString& level = {});

private:
    void emitAt(QtMsgType type, bool enabled, const QJSValue& a,
                const QJSValue& b, const QJSValue& c, const QJSValue& d);
    static QString joinArgs(const QJSValue& a, const QJSValue& b,
                            const QJSValue& c, const QJSValue& d);

    QLoggingCategory* m_cat;
};

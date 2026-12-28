#pragma once

#include "wui-element.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QIODevice>
#include <QJSValue>
#include <QPointer>
#include <QSize>
#include <QStringDecoder>
#include <QTimer>

class WuiPage;
class WuiTerminal;

// The other end of a terminal in the browser, as a device: what is written to it is
// shown there, and what it has to read are the frames StreamTty of the Tui module
// understands (keys, resize, handshake). That is all the two modules have in common.
//
// Whoever draws on it takes it over: a Tui Screen makes it its child and deletes it.
class WuiTerminalDevice : public QIODevice {
    Q_OBJECT
    // Read by the Tui Screen, which would otherwise have to guess from the first bytes.
    Q_PROPERTY(QString ttyProtocol READ ttyProtocol CONSTANT)

public:
    explicit WuiTerminalDevice(WuiTerminal* terminal);

    QString ttyProtocol() const { return QStringLiteral("stream"); }

    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return m_in.size() + QIODevice::bytesAvailable(); }

    enum Frame : char { Keys = 1, Resize = 2, Handshake = 3 };
    // Dropped while nobody reads, except for the last handshake, which waits for a reader.
    void send(Frame type, const QByteArray& payload);
    void hangUp();       // the terminal is gone

protected:
    qint64 readData(char* data, qint64 max) override;
    qint64 writeData(const char* data, qint64 size) override;
    void connectNotify(const QMetaMethod& signal) override;

private:
    QPointer<WuiTerminal> m_terminal;
    QByteArray m_in;
};

// `Terminal {}` — a terminal in the page (plans/035-tui-in-browser.md). The browser's
// half is web/terminal.js, a hook on an element of its own tag, <qore-terminal>.
//
//   Terminal { id: term }
//   Gallery { ttyDevice: term.device }          // a Tui Screen, in a file of its own
//
//   Terminal { id: log; onTyped: (text) => serial.write(text) }
//   … log.write(serial.readAll())
//
// Output goes out while a browser shows the element, gathered for a moment, and no
// further ahead than the browser has shown (it reports that). One that is new, was
// reloaded or fell too far behind starts with an empty screen: a Tui Screen then draws
// everything again, and the end of what write() was given is repeated.
class WuiTerminal : public WuiElement {
    Q_OBJECT
    QML_NAMED_ELEMENT(Terminal)

    Q_PROPERTY(QObject* device READ device NOTIFY deviceChanged)
    // What fits in, as the browser measured it. 0 until then.
    Q_PROPERTY(int columns READ columns NOTIFY sizeChanged)
    Q_PROPERTY(int rows READ rows NOTIFY sizeChanged)

public:
    explicit WuiTerminal(QObject* parent = nullptr);
    ~WuiTerminal() override;

    QObject* device();
    int columns() const { return m_size.width(); }
    int rows() const { return m_size.height(); }

    // Text and escape sequences to show: a string, or bytes (UTF-8) as an ArrayBuffer or
    // a typed array. A line may end with a bare "\n".
    Q_INVOKABLE void write(const QJSValue& data);

    void show(const QByteArray& bytes);     // from the device

signals:
    void deviceChanged();
    void sizeChanged();
    // What was typed or pasted, as a terminal sends it: "\r" for Enter, "\x1b[A" for Up.
    void typed(const QString& text);

    // From the hook in the browser.
    void _opened(const QVariant& size);     // it starts, with nothing on the screen
    void _resized(const QVariant& size);
    void _typed(const QVariant& text);
    void _shown(const QVariant& length);    // so much of the output since the start

private:
    bool takeSize(const QVariant& size);
    QByteArray sizeAsJson(bool withColors) const;
    void start();
    void flush();
    void scheduleFlush();
    void leave();

    QPointer<WuiTerminalDevice> m_device;
    QPointer<WuiPage> m_page;
    QSize m_size{0, 0};
    bool m_open = false;                    // a browser shows it
    bool m_refusalLogged = false;

    QByteArray m_history;                   // the end of what write() was given
    QByteArray m_pending;                   // not sent yet
    QStringDecoder m_decoder;
    QTimer m_flushTimer;
    QElapsedTimer m_sinceFlush;
    qint64 m_sent = 0;                      // UTF-16 units, as the browser counts
    qint64 m_shown = 0;
    bool m_lost = false;                    // m_pending grew too large and was dropped
};

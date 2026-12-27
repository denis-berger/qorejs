#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QQmlEngine;

// One end of a link between two engines of this process, where the state seam has a
// WebSocket otherwise: `--serve-web --shared-state` has the document in the host's
// engine and a client of it in every tab's. Text goes across, never a value: a
// QJSValue belongs to its engine. It has what lib/device-remote.qml and
// state-publisher.js use of a JsWebSocket.
//
// JS global in the embedded hosts:
//   var link = __qoreLocalLink();                    // the host's end
//   session.setGlobal("__qoreStateLink", link.farEnd());
//   link.opened.connect(...)                         // the tab is listening
//   link.close();                                    // when the tab is gone
//
// Frames arrive from the event loop, as a socket's do: neither engine is called while
// it is in the middle of something. Except what the host sends while the tab opens the
// link. open() returns that, so a tab has the state before its first paint.
class LocalLink : public QObject {
    Q_OBJECT
public:
    // Both ends live until close(), or as long as `owner`. No engine collects them.
    static LocalLink* makePair(QObject* owner);

    Q_INVOKABLE QObject* farEnd() const { return m_far; }
    Q_INVOKABLE QStringList open();
    Q_INVOKABLE void send(const QString& text);
    // Ends the link without a word to the far end: it goes with its session.
    Q_INVOKABLE void close(int code = 1000, const QString& reason = QString());

signals:
    void opened();                                   // the far end called open()
    void message(const QString& text);
    // A socket has these too. Never emitted: a link cannot fail.
    void connected();
    void closed(int code, const QString& reason);
    void error(const QString& reason);

private:
    explicit LocalLink(QObject* owner) : QObject(owner) {}

    QPointer<LocalLink> m_far;
    bool                m_opening = false;
    QStringList         m_early;                     // what came during open()
};

void installLocalLink(QQmlEngine& engine);

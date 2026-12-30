#pragma once

#include <QObject>
#include <QQmlEngine>

#include "event-tracker.h"

// Keeps an object that a script has made alive while it holds something live: a listener, an open
// socket, a timer, a request. When the script drops its last reference, the garbage collector would
// take it, and the harm goes further: a listening server deletes its sockets without `closed`, a
// handler that still has one throws at the next send(), and a throw out of a NOTIFY handler stops all
// signals to JS in the whole process (plans/009-tui-remote.md §10.5a).
//
// So what retains the tracker is not collected, see KeepAlive.
//
// An object that had a C++ owner before keeps it (the JsWebSocket of a JsHttpServer).
//
// Pinned means the engine no longer deletes the object, not even when the engine
// itself goes (a Session's, a Worker's): the object is then deleted here, or its
// port would stay bound and the tracker retained for good.
//
// Not at once: since Qt 6.12 the engine says destroyed() before V4 and the QML objects are gone. A
// handler would still be called, and a binding on the object would crash (quirk #45).
class GcPin {
public:
    void pin(QObject* o)
    {
        if (m_pinned || !o)
            return;
        if (QQmlEngine::objectOwnership(o) != QQmlEngine::JavaScriptOwnership)
            return;                                  // someone else owns it
        QQmlEngine::setObjectOwnership(o, QQmlEngine::CppOwnership);
        m_pinned = true;
        if (QJSEngine* engine = qjsEngine(o))
            m_engineGone = QObject::connect(engine, &QObject::destroyed, o,
                                            [o] { deleteLeftover(o); });
    }

    void unpin(QObject* o)
    {
        if (!m_pinned || !o)
            return;
        QObject::disconnect(m_engineGone);
        QQmlEngine::setObjectOwnership(o, QQmlEngine::JavaScriptOwnership);
        m_pinned = false;
    }

    // Deletes the pinned objects of the engines that this thread has deleted. ~EventTracker() does
    // it, too. In a host with neither the event loop does.
    static void deleteLeftovers();

private:
    static void deleteLeftover(QObject* o);

    bool                    m_pinned = false;
    QMetaObject::Connection m_engineGone;
};

// For an object that is worth waiting for while it is in some state: a timer that runs, a socket that
// is open. From begin() to end() it keeps the process and is not collected. Both may be called again
// without a change. `tracker` is null in a host without auto-quit.
class KeepAlive {
public:
    void begin(QObject* o, EventTracker* tracker)
    {
        if (!m_retained && tracker) {
            tracker->retain();
            m_retained = true;
        }
        m_pin.pin(o);
    }

    void end(QObject* o, EventTracker* tracker)
    {
        if (m_retained && tracker) {
            tracker->release();
            m_retained = false;
        }
        m_pin.unpin(o);
    }

private:
    bool  m_retained = false;
    GcPin m_pin;
};

// Gives an object that has done its work to the script that may still hold it:
// it goes when the script drops it. Its connections go now, because a handler
// that uses the object keeps it alive through its own connection.
inline void handToScript(QObject* o)
{
    QObject::disconnect(o, nullptr, nullptr, nullptr);
    o->setParent(nullptr);
    QQmlEngine::setObjectOwnership(o, QQmlEngine::JavaScriptOwnership);
}

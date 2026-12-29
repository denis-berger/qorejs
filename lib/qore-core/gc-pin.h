#pragma once

#include <QObject>
#include <QQmlEngine>

// Keeps an object that a script has made alive while it holds something live: a listener, an open
// socket, a timer, a request. When the script drops its last reference, the garbage collector would take
// it, and the harm goes further: a listening server deletes its sockets without `closed`, a handler that
// still has one throws at the next send(), and a throw out of a NOTIFY handler stops all signals to JS
// in the whole process (plans/009-tui-remote.md §10.5a).
//
// So what retains the tracker is not collected: pin and unpin belong into retainTracker() and
// releaseTracker().
//
// An object that had a C++ owner before keeps it (the JsWebSocket of a JsHttpServer).
//
// Pinned means the engine no longer deletes the object, not even when the engine
// itself goes (a Session's, a Worker's): the object is then deleted here, or its
// port would stay bound and the tracker retained for good.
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
                                            [o] { delete o; });
    }

    void unpin(QObject* o)
    {
        if (!m_pinned || !o)
            return;
        QObject::disconnect(m_engineGone);
        QQmlEngine::setObjectOwnership(o, QQmlEngine::JavaScriptOwnership);
        m_pinned = false;
    }

    bool isPinned() const { return m_pinned; }

private:
    bool                    m_pinned = false;
    QMetaObject::Connection m_engineGone;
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

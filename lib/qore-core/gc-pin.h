#pragma once

#include <QObject>
#include <QQmlEngine>

// Keep a JS-constructed binding object alive while it holds a live async
// resource (a bound listener, an open socket, a running timer, an in-flight
// request).
//
// A binding constructed from JS has JavaScriptOwnership, so a script that drops
// its last reference has the object collected out from under the resource. The
// damage is not local: destroying a listening server closes its listener AND
// deletes every child socket wrapper WITHOUT emitting `closed`, so a JS closure
// still holding one throws a TypeError on the next send() — and a throw
// escaping a NOTIFY handler wedges V4 signal->JS dispatch for the whole process
// (the symptom chased in plans/009-tui-remote.md §10.5a).
//
// The invariant this restores: an object that has retained the EventTracker
// holds a live resource, and a live resource is not collectable. Pin and unpin
// therefore sit inside retainTracker()/releaseTracker(), sharing their lifetime.
//
// The prior ownership is remembered so an object that was ALREADY CppOwned by
// its creator — a server-side JsWebSocket, parented to and pinned by its
// JsHttpServer — is never flipped to JavaScriptOwnership by an unpin it did not
// ask for.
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

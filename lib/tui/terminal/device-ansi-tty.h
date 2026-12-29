#pragma once

#include "tui/terminal/ansi-tty.h"

#include <QByteArray>
#include <QIODevice>
#include <QPointer>

// What StreamTty and TelnetTty have in common: a terminal at the other end of an open QIODevice,
// usually a socket, which they own. All output goes through send(). No Q_OBJECT, like those two.
class DeviceTty : public TuiAnsiTty {
protected:
    explicit DeviceTty(QIODevice* device, QObject* parent)
        : TuiAnsiTty(parent), m_device(device)
    {
        Q_ASSERT(device);
        device->setParent(this);   // take ownership — lifetime tied to the tty
    }

    // A device takes whatever it is given and keeps it in memory, so a peer that
    // stops reading while the screen keeps changing has to be given up at some
    // point: a full screen is some 10 kB, so this one is minutes behind.
    static constexpr qint64 kMaxUnsent = 8 * 1024 * 1024;

    bool send(const QByteArray& bytes)
    {
        if (!m_device || m_peerGone)
            return false;
        if (m_device->bytesToWrite() <= kMaxUnsent)
            return m_device->write(bytes) >= 0;
        qWarning("Tui: the remote terminal does not read, %lld bytes wait for it — dropped",
                 qlonglong(m_device->bytesToWrite()));
        giveUp();
        return false;
    }

    // Done with this peer: nothing is sent to it or read from it any more. Queued: a
    // host destroys the screen on closed(), which may be rendering or handling a key.
    void giveUp()
    {
        if (m_peerGone)
            return;
        m_peerGone = true;
        QMetaObject::invokeMethod(this, [this] { emit closed(); }, Qt::QueuedConnection);
    }

    // What the device has to read. Empty, and thrown away, once the peer is given up.
    QByteArray receive()
    {
        const QByteArray bytes = m_device ? m_device->readAll() : QByteArray();
        return m_peerGone ? QByteArray() : bytes;
    }

    // Restores the terminal of the client, once. The event loop is about to end (aboutToQuit), so
    // this waits until the bytes have left the socket. Not if the peer is gone: Qt would only warn.
    void sendRestore()
    {
        if (!m_restore.isEmpty() && send(m_restore))
            m_device->waitForBytesWritten(200);
        m_restore.clear();
    }

    QPointer<QIODevice> m_device;
    QByteArray          m_restore;
    bool                m_peerGone = false;   // it left, or it was given up
};

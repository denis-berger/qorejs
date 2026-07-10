#pragma once

#include "tui/terminal/ansi-tty.h"

#include <QByteArray>
#include <QIODevice>
#include <QPointer>
#include <QSize>

// StreamTty — a TuiAnsiTty backed by any open QIODevice (a connected
// QTcpSocket, QSslSocket, QLocalSocket, pipe, ...). Slice 2 of the terminal
// abstraction (plans/tui-terminal-abstraction.md §2.1): the remote/transport
// cut. ANSI rung-1 — present()'s already-emitted ANSI flows straight to
// write(), and keystrokes arrive on readyRead.
//
// Wraps QIODevice (QtCore) so the Tui module stays QtNetwork-free: the HOST owns
// the socket (its Qore.Network QTcpSocket) and injects the open device here via
// TuiScreenBase::injectTty (Decision §7.4: transport is a host concern). No
// statics, no termios, no signal handlers -> N instances coexist on one event
// loop (the multi-terminal enabler). size()/colorTier() are host-set from the
// client handshake (§7.1) before the first present(); setSize re-emits
// sizeChanged so the Screen re-clamps + re-renders.
//
// Lifetime: takes ownership of the device (reparented to this). stop() emits the
// registered restore sequence (§5.3) so the client terminal is restored cleanly
// even if the connection stays open; a dropped connection (readChannelFinished)
// surfaces as closed() — the client self-resets.
//
// Header-only (like Headless/Buffer): it adds no signals/slots/properties of its
// own, so it needs no Q_OBJECT/moc — it emits TuiAnsiTty's inherited signals and
// wires the device via connect-lambdas.
class StreamTty : public TuiAnsiTty {
public:
    explicit StreamTty(QIODevice* device, QObject* parent = nullptr)
        : TuiAnsiTty(parent), m_device(device)
    {
        Q_ASSERT(device);
        device->setParent(this);   // take ownership — lifetime tied to the tty
        connect(device, &QIODevice::readyRead, this, [this] {
            if (!m_device)
                return;
            const QByteArray bytes = m_device->readAll();
            if (!bytes.isEmpty())
                emit dataReceived(bytes);
        });
        connect(device, &QIODevice::readChannelFinished, this, [this] {
            if (!m_device)
                return;
            // Drain any buffered trailing bytes before reporting the close.
            const QByteArray tail = m_device->readAll();
            if (!tail.isEmpty())
                emit dataReceived(tail);
            emit closed();
        });
    }

    // Host-set from the client handshake. setSize re-emits sizeChanged (drives
    // the first-frame-on-first-sizeChanged rule, §4/§7.1).
    void setSize(QSize s)
    {
        if (m_size == s)
            return;
        m_size = s;
        emit sizeChanged();
    }
    void setColorTier(tui::ColorTier t) { m_tier = t; }

    bool write(const QByteArray& ansi) override
    {
        return m_device && m_device->write(ansi) >= 0;
    }
    QSize size() const override { return m_size; }
    tui::ColorTier colorTier() const override { return m_tier; }
    bool isInteractive() const override { return true; }   // runs the input pipeline
    void setRawMode(bool) override {}      // client owns its termios
    void setAltScreen(bool) override {}    // in-band ANSI; StreamTty doesn't track it
    void start() override {}               // device is already open
    void stop() override
    {
        // Send the registered teardown bytes once (§5.3) so a still-open client
        // is restored; a dropped connection self-resets at the client. Idempotent.
        // stop() runs at aboutToQuit (host hook) with the event loop unwinding,
        // so block until the bytes actually leave the socket — otherwise they
        // sit in the write buffer and die with the process. waitForBytesWritten
        // is a QIODevice virtual (QAbstractSocket overrides it); QtCore-safe.
        if (m_device && !m_restore.isEmpty()) {
            m_device->write(m_restore);
            m_device->waitForBytesWritten(200);
            m_restore.clear();
        }
    }
    void setRestoreSequence(const QByteArray& seq) override { m_restore = seq; }

private:
    QPointer<QIODevice> m_device;
    QSize               m_size{80, 24};
    tui::ColorTier      m_tier = tui::ColorTier::Ansi16;
    QByteArray          m_restore;
};

#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQmlIntegration>

#include "gc-pin.h"

class EventTracker;
class JsRttChannel;
class RttBackend;

// RttSession — the single JS/QML-facing handle on a SEGGER RTT connection
// (plans/done/022-rtt-terminal.md). RTT is a ring buffer in target RAM that a debug
// probe reads without halting the CPU; Zephyr conventionally puts its shell on
// channel 0 (up+down) and its log backend on channel 1 (up only).
//
// ONE type, TWO transports (plan §D1): a native backend that dlopens SEGGER's
// libjlinkarm.so and drives the probe directly, and a TCP backend that speaks to
// `openocd`'s `rtt server` channel pipes. The split lives behind an internal
// RttBackend, never in this class, because only the native backend needs a poll
// timer — RTT has no readiness signal, unlike a QTcpSocket's readyRead. Callers
// name a transport only in the open() option map; everything after that is
// transport-agnostic.
//
// NEVER THROWS when the J-Link library is absent (plan §D4). Construction always
// succeeds, jlinkAvailable() reports false, and open({transport:'jlink'}) returns
// false with an errorString naming the paths tried — so a UI can start anyway and
// say "J-Link tools not found — use --tcp".
//
// This class carries real NOTIFY-backed Q_PROPERTYs, unlike the other Qore.*
// plugin wrappers: a status bar binds `session.connected` declaratively. No
// Q_INVOKABLE may share a property's name (quirk #13 — the property wins and
// shadows the method).
class JsRttSession : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(RttSession)

    Q_PROPERTY(Transport transport READ transport NOTIFY transportChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(int pollInterval READ pollInterval WRITE setPollInterval
                   NOTIFY pollIntervalChanged)
    Q_PROPERTY(QString libraryPath READ libraryPath NOTIFY libraryPathChanged)
    Q_PROPERTY(QString lineEnding READ lineEnding WRITE setLineEnding
                   NOTIFY lineEndingChanged)
    Q_PROPERTY(QString description READ description NOTIFY descriptionChanged)

public:
    // Which wire the session runs on. `Auto` picks JLink when the library is
    // available, else Tcp when host/ports were supplied.
    enum Transport { Auto = 0, JLink = 1, Tcp = 2 };
    Q_ENUM(Transport)

    // Target debug interface, mirroring the DLL's TIF_Select argument.
    enum Interface { JTAG = 0, SWD = 1 };
    Q_ENUM(Interface)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsRttSession(QObject* parent = nullptr);
    ~JsRttSession() override;

    // --- probes -------------------------------------------------------------
    // All three are non-throwing and safe on a machine with no SEGGER software.

    // True when libjlinkarm.so was located, opened and had every required
    // symbol. Attempts the load on first call.
    Q_INVOKABLE bool jlinkAvailable();
    // The bound library path, or "" when unavailable. Shown in a status bar.
    Q_INVOKABLE QString jlinkLibraryPath();
    // The DLL version as "V9.24a", or "" when unavailable.
    Q_INVOKABLE QString jlinkVersion();

    // --- lifecycle ----------------------------------------------------------

    // Establish the link. Returns false and sets errorString on ANY failure —
    // bad options, missing library, unreachable host — and never throws (§D4).
    //
    // Common keys: `transport` ("auto"|"jlink"|"tcp", or the enum int),
    //              `pollInterval` (ms).
    // jlink:       `device` (required), `interface` ("swd"|"jtag"), `speed`
    //              (kHz or "auto"), `serialNumber`, `libraryPath`.
    // tcp:         `host` (default 127.0.0.1), `ports` (required, a
    //              {channel: port} map), `connectTimeout` (ms).
    Q_INVOKABLE bool open(const QVariantMap& opts);
    // Idempotent. Never emits error(); a deliberate close is not a failure.
    Q_INVOKABLE void close();

    // The channel object for RTT up-channel `up`, creating it on first call and
    // returning the SAME object thereafter — two objects for one up channel
    // would both receive its bytes and break the "only that channel" guarantee.
    //
    // `down < 0` (the default) means read-only, which is the log channel's
    // shape. A later call may upgrade a read-only channel to duplex by naming a
    // down channel; a conflicting down channel warns and keeps the first.
    //
    // Channels outlive open()/close() so a UI keeps its scrollback and its
    // bindings across a reconnect.
    Q_INVOKABLE JsRttChannel* channel(int up, int down = -1);

    // Called by JsRttChannel. Not part of the JS surface.
    qint64 writeToChannel(JsRttChannel* channel, const QByteArray& bytes);
    void reportWarning(const QString& message) { emit warning(message); }
    QString lineEnding() const { return m_lineEnding; }

    // --- properties ---------------------------------------------------------

    Transport transport() const { return m_transport; }
    bool    isConnected() const { return m_connected; }
    QString errorString() const { return m_errorString; }
    QString libraryPath() const { return m_libraryPath; }

    // Base poll interval in ms for the native backend, clamped to [1, 1000].
    // Inert on the TCP transport, which is readyRead-driven.
    int  pollInterval() const { return m_pollInterval; }
    void setPollInterval(int ms);

    // What writeLine() appends. "\n" suits Zephyr's shell; a device wanting
    // CRLF can set it.
    void setLineEnding(const QString& eol);

    // One line describing the live link, for a status bar. Empty when closed.
    QString description() const;

signals:
    void transportChanged();
    void connectedChanged();
    void errorStringChanged();
    void pollIntervalChanged();
    void libraryPathChanged();
    void lineEndingChanged();
    void descriptionChanged();

    // Declared on THIS class rather than inherited: surfacing an inherited
    // signal through newQMetaObject is unverified, own signals are certain
    // (see lib/qt-bindings/httpserver/js-web-socket.h).
    void opened();
    void closed();
    void error(const QString& message);     // fatal — the session is down
    void warning(const QString& message);   // transient — e.g. a USB hiccup

protected:
    void setErrorString(const QString& s);
    // Sets errorString and returns false, so validation reads as
    // `return fail("...")` rather than two statements at every exit.
    bool fail(const QString& message);

    // Decide which wire to use. `Auto` resolves to Tcp when `ports` is present,
    // else JLink when the library loads. Returns false (via fail()) when
    // neither applies.
    bool resolveTransport(const QVariantMap& opts, Transport* out);

    // The single fatal path, reached from any backend's fatal() — so a UI's
    // error handling is transport-agnostic. Tears down, emits error() then
    // closed(), and releases the tracker.
    void onBackendFatal(const QString& message);
    void teardown();

    void retainTracker();
    void releaseTracker();

    static thread_local EventTracker* s_tracker;

    Transport m_transport = Auto;
    bool    m_connected = false;
    int     m_opens = 0;            // tells one open() from the next
    int     m_pollInterval = 10;
    QString m_errorString;
    QString m_libraryPath;
    QString m_lineEnding = QStringLiteral("\n");

    RttBackend* m_backend = nullptr;
    // Keyed on the UP channel alone — see channel().
    QHash<int, JsRttChannel*> m_channels;

    // "Retained the tracker ⇒ holds a live resource ⇒ not collectable"
    // (lib/qore-core/gc-pin.h). Pin/unpin sit inside the retain/release pair.
    bool  m_retained = false;
    GcPin m_gcPin;
};

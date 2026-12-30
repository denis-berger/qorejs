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

// A SEGGER RTT connection, over the J-Link library or over openocd's `rtt server`. open() names the
// transport; behind it a RttBackend does the work, and nothing else here knows which one. The API
// is in docs/qorejs/06-qore-namespace.md, "Qore.JLink".
//
// Nothing here throws. Without the library open() is false and errorString says why, so that a UI
// can start anyway.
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
    // `Auto`: Tcp if there are `ports`, else JLink if the library is there.
    enum Transport { Auto = 0, JLink = 1, Tcp = 2 };
    Q_ENUM(Transport)

    // As TIF_Select of the library counts them.
    enum Interface { JTAG = 0, SWD = 1 };
    Q_ENUM(Interface)

    static void setTracker(EventTracker* t) { s_tracker = t; }

    Q_INVOKABLE explicit JsRttSession(QObject* parent = nullptr);
    ~JsRttSession() override;

    // --- probes -------------------------------------------------------------
    // The first call of each tries to load the library.

    Q_INVOKABLE bool jlinkAvailable();
    // "" when there is none.
    Q_INVOKABLE QString jlinkLibraryPath();
    // "V9.24a"; "" when there is none.
    Q_INVOKABLE QString jlinkVersion();

    // --- lifecycle ----------------------------------------------------------

    // False with errorString on any failure.
    //
    // All:    `transport` ("auto", "jlink", "tcp" or the enum), `pollInterval` (ms).
    // jlink:  `device` (required), `interface` ("swd", "jtag"), `speed` (kHz or "auto"),
    //         `serialNumber`, `libraryPath`.
    // tcp:    `host` (127.0.0.1), `ports` (required, { channel: port }), `connectTimeout` (ms).
    Q_INVOKABLE bool open(const QVariantMap& opts);
    // Emits no error().
    Q_INVOKABLE void close();

    // The channel for the up channel `up`, the same object each time: two would both get its bytes.
    // `down` < 0 is read-only. A later call may add the down channel; one that names another
    // warns and keeps the first. Channels outlive open() and close().
    Q_INVOKABLE JsRttChannel* channel(int up, int down = -1);

    // For JsRttChannel.
    qint64 writeToChannel(JsRttChannel* channel, const QByteArray& bytes);
    void reportWarning(const QString& message) { emit warning(message); }
    QString lineEnding() const { return m_lineEnding; }

    // --- properties ---------------------------------------------------------

    Transport transport() const { return m_transport; }
    bool    isConnected() const { return m_connected; }
    QString errorString() const { return m_errorString; }
    QString libraryPath() const { return m_libraryPath; }

    // In ms, 1 to 1000. Over TCP nothing polls.
    int  pollInterval() const { return m_pollInterval; }
    void setPollInterval(int ms);

    // What writeLine() adds, "\n" by default.
    void setLineEnding(const QString& eol);

    // For a status bar; empty when closed.
    QString description() const;

signals:
    void transportChanged();
    void connectedChanged();
    void errorStringChanged();
    void pollIntervalChanged();
    void libraryPathChanged();
    void lineEndingChanged();
    void descriptionChanged();

    void opened();
    void closed();
    void error(const QString& message);     // the session is down
    void warning(const QString& message);   // it goes on

protected:
    void setErrorString(const QString& s);
    // Sets errorString and returns false.
    bool fail(const QString& message);

    bool resolveTransport(const QVariantMap& opts, Transport* out);

    // The one way down when a backend gives up: ends the session, error(), closed().
    void onBackendFatal(const QString& message);
    void teardown();

    void retainTracker()  { m_alive.begin(this, s_tracker); }
    void releaseTracker() { m_alive.end(this, s_tracker); }

    static thread_local EventTracker* s_tracker;

    Transport m_transport = Auto;
    bool    m_connected = false;
    int     m_opens = 0;            // tells one open() from the next
    int     m_pollInterval = 10;
    QString m_errorString;
    QString m_libraryPath;
    QString m_lineEnding = QStringLiteral("\n");

    RttBackend* m_backend = nullptr;
    // By up channel.
    QHash<int, JsRttChannel*> m_channels;

    KeepAlive m_alive;          // while it is open
};

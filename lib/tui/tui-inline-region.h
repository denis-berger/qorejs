#pragma once

#include "tui-screen-base.h"

#include <QStringList>

class TuiInlineRegion : public TuiScreenBase {
    Q_OBJECT
    QML_NAMED_ELEMENT(InlineRegion)

    Q_PROPERTY(int regionHeight READ regionHeight WRITE setRegionHeight NOTIFY regionHeightChanged)
    Q_PROPERTY(bool clearOnExit READ clearOnExit WRITE setClearOnExit NOTIFY clearOnExitChanged)

    // Temporarily take the WHOLE terminal (alt-screen) instead of the bottom
    // region — how a host hands the screen to a modal and takes it back. While
    // true the region is the terminal, overlays (Popup) work, and log() has no
    // scrollback to scroll into so its lines are buffered until the flip back.
    // The normal buffer is untouched underneath, so the region and everything
    // above it come back exactly as they were. Screen is always fullscreen and
    // has no such property.
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY fullscreenChanged)

public:
    explicit TuiInlineRegion(QObject* parent = nullptr);
    ~TuiInlineRegion() override;

    void componentComplete() override;

    int  regionHeight() const { return m_regionHeight; }
    void setRegionHeight(int v);

    bool clearOnExit() const { return m_clearOnExit; }
    void setClearOnExit(bool v);

    bool fullscreen() const;
    void setFullscreen(bool v);

    Q_INVOKABLE void log(const QString& text);

signals:
    void logged(const QString& text);
    void regionHeightChanged();
    void clearOnExitChanged();
    void fullscreenChanged();

protected:
    void prepareRegion(int termRows) override;

private:
    // Move the cursor out of the live region (or erase it) so the shell prompt
    // resumes on a clean line. Idempotent — runs on QCoreApplication::aboutToQuit
    // (a host may leak its engine at exit, and then the destructor never
    // fires) and again from the destructor as a fallback.
    void emitExitSequence();
    // The rows the region gets of `termRows`: at least one, and the line of the
    // prompt stays free. Warns once if that is less than asked for.
    int fittingHeight(int termRows);
    // Scroll what is on the screen up by `lines`, into the scrollback: the region
    // claims fresh lines and draws over nothing. On the first ready tty (at
    // componentComplete, or the first frame after a StreamTty handshake), and
    // when the region grows.
    void claimLines(int lines);

    int         m_regionHeight = 0;       // asked for
    int         m_usedHeight = 0;         // on the screen; 0 until the first claim
    int         m_usedTermRows = 0;       // of the terminal, then
    bool        m_clearOnExit = false;
    bool        m_shrinkWarned = false;
    bool        m_exited = false;
    // log() lines emitted while fullscreen; replayed into the scrollback when
    // the region comes back. Bounded so a chatty modal cannot grow it forever.
    QStringList m_pendingLog;
    bool        m_pendingWarned = false;   // one cap-hit warning per fullscreen stay
};

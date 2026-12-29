#pragma once

#include "tui-screen-base.h"

#include <QStringList>

class TuiInlineRegion : public TuiScreenBase {
    Q_OBJECT
    QML_NAMED_ELEMENT(InlineRegion)

    Q_PROPERTY(int regionHeight READ regionHeight WRITE setRegionHeight NOTIFY regionHeightChanged)
    Q_PROPERTY(bool clearOnExit READ clearOnExit WRITE setClearOnExit NOTIFY clearOnExitChanged)

    // The whole terminal (alternate screen) instead of the region, for a modal, and back. Meanwhile a
    // Popup has room, and log() keeps its lines for later. Then all is on the screen as it was before.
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
    // Moves the cursor out of the region (or erases it), so that the prompt of the shell gets a line of
    // its own. Once: when the program quits, else in the destructor.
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
    // From log(), while fullscreen.
    QStringList m_pendingLog;
    bool        m_pendingWarned = false;   // one cap-hit warning per fullscreen stay
};

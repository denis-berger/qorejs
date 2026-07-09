#pragma once

#include "tui-screen-base.h"

class TuiInlineRegion : public TuiScreenBase {
    Q_OBJECT
    QML_NAMED_ELEMENT(InlineRegion)

    Q_PROPERTY(int regionHeight READ regionHeight WRITE setRegionHeight NOTIFY regionHeightChanged)
    Q_PROPERTY(bool clearOnExit READ clearOnExit WRITE setClearOnExit NOTIFY clearOnExitChanged)

public:
    explicit TuiInlineRegion(QObject* parent = nullptr);
    ~TuiInlineRegion() override;

    void componentComplete() override;

    int  regionHeight() const { return m_regionHeight; }
    void setRegionHeight(int v);

    bool clearOnExit() const { return m_clearOnExit; }
    void setClearOnExit(bool v);

    Q_INVOKABLE void log(const QString& text);

    // No alt-screen / room above the live region to float a modal into.
    bool overlaysSupported() const override { return false; }

signals:
    void logged(const QString& text);
    void regionHeightChanged();
    void clearOnExitChanged();

protected:
    void prepareRegion(int termRows) override;
    void onSigwinch() override;

private:
    // Move the cursor out of the live region (or erase it) so the shell prompt
    // resumes on a clean line. Idempotent — runs on QCoreApplication::aboutToQuit
    // (the engine, and thus this object, is typically leaked at exit so the
    // destructor never fires) and again from the destructor as a fallback.
    void emitExitSequence();

    int  m_regionHeight = 0;
    bool m_clearOnExit = false;
    bool m_shrinkWarned = false;
    bool m_exited = false;
};

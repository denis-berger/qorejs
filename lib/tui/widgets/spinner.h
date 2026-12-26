#pragma once

#include "../tui-item.h"

#include <QTimer>

// One character that changes while something goes on. The timer only runs while it is
// drawn: hidden or scrolled away, it costs nothing.
class TuiSpinner : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Spinner)

    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(SpinnerStyle style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(int interval READ interval WRITE setInterval NOTIFY intervalChanged)
    Q_PROPERTY(int fg READ fg WRITE setFg NOTIFY fgChanged)
    Q_PROPERTY(int bg READ bg WRITE setBg NOTIFY bgChanged)
    // The host owns the frame index; skin appearances read it to paint the
    // current animation frame without owning a Timer of their own.
    Q_PROPERTY(int frameIndex READ frameIndex NOTIFY frameIndexChanged)

public:
    // Animated-indicator frame sets.  Values are arbitrary (no Yoga mirror);
    // QML reads them as Spinner.Dots / Spinner.Line / Spinner.Box / Spinner.Star.
    enum SpinnerStyle { Dots = 0, Line = 1, Box = 2, Star = 3 };
    Q_ENUM(SpinnerStyle)

    explicit TuiSpinner(QObject* parent = nullptr);

    bool         running() const;
    void         setRunning(bool v);
    SpinnerStyle style() const;
    void         setStyle(SpinnerStyle v);
    int     interval() const;
    void    setInterval(int v);
    int     fg() const;
    void    setFg(int v);
    int     bg() const;
    void    setBg(int v);
    int     frameIndex() const { return m_frameIndex; }
    // What is drawn for it.
    Q_INVOKABLE QString frameText() const;

    void paint(tui::CellBuffer& buf, tui::ColorTier tier) override;

signals:
    void runningChanged();
    void styleChanged();
    void intervalChanged();
    void fgChanged();
    void bgChanged();
    void frameIndexChanged();

protected:
    QString skinRoleName() const override { return QStringLiteral("Spinner"); }
    void    drawLook(TuiPainter* p) override;
    YGSize  measureLook(const tui::MeasureConstraint& c) override;

private:
    void advance();

    bool         m_running = true;
    SpinnerStyle m_style = Dots;
    int          m_interval = 80;
    int      m_fg = -1;
    int      m_bg = -1;
    int      m_frameIndex = 0;
    bool     m_drawn = false;    // since the last tick
    QTimer*  m_timer = nullptr;
};

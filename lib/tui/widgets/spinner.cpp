#include "spinner.h"

#include "tui/render/cell-buffer.h"
#include "tui/render/unicode-width.h"

// -----------------------------------------------------------------------------

// Frame sets used by both the fast-path paint and the appearance delegate.
static const char* kDots[] = {
    "⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"
};
static const char* kLine[] = { "|", "/", "-", "\\" };
static const char* kBox[]  = { "◰", "◳", "◲", "◱" };
static const char* kStar[] = { "✶", "✸", "✹", "✺", "✹", "✷" };

struct FrameSet {
    const char* const* frames;
    int count;
};

// -----------------------------------------------------------------------------

static FrameSet frameSetFor(TuiSpinner::SpinnerStyle s)
{
    switch (s) {
    case TuiSpinner::Line: return { kLine, 4 };
    case TuiSpinner::Box:  return { kBox,  4 };
    case TuiSpinner::Star: return { kStar, 6 };
    case TuiSpinner::Dots:
    default:               return { kDots, 10 };
    }
}

// -----------------------------------------------------------------------------

// C++ default appearance for the Model-B delegate path.
class TuiSpinnerAppearance : public TuiItem {
public:
    explicit TuiSpinnerAppearance(TuiSpinner* host)
        : TuiItem(host), m_host(host) {
        YGNodeSetMeasureFunc(yogaNode(), measure);
    }

    static YGSize measure(YGNodeConstRef, float, YGMeasureMode,
                          float, YGMeasureMode) {
        return {1.0f, 1.0f};
    }

    void paint(tui::CellBuffer& buf, tui::ColorTier) override {
        if (!isVisible() || !m_host) return;
        FrameSet fs = frameSetFor(m_host->style());
        int idx = m_host->frameIndex() % fs.count;
        QString frame = QString::fromUtf8(fs.frames[idx]);

        tui::Style base = themed(tui::Role::Base, m_host->fg(), m_host->bg());
        tui::Style acc  = secondaryStyle(tui::Role::Accent, base);
        beginPaint(buf)->text(0, 0, frame, acc.fg, acc.bg, uint8_t(acc.attrs));
    }

    TuiSpinner* m_host;
};

// -----------------------------------------------------------------------------
// Fast-path (inline) measure + paint

static YGSize spinnerMeasureFunc(YGNodeConstRef, float, YGMeasureMode,
                                 float, YGMeasureMode)
{
    return {1.0f, 1.0f};
}

// -----------------------------------------------------------------------------

TuiSpinner::TuiSpinner(QObject* parent)
    : TuiItem(parent)
{
    YGNodeSetMeasureFunc(yogaNode(), spinnerMeasureFunc);
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &TuiSpinner::advance);
    if (m_running)
        m_timer->start(m_interval);
}

// -----------------------------------------------------------------------------

bool TuiSpinner::running() const
{
    return m_running;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setRunning(bool v)
{
    if (m_running == v)
        return;
    m_running = v;
    if (v)
        m_timer->start(m_interval);
    else
        m_timer->stop();
    emit runningChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiSpinner::SpinnerStyle TuiSpinner::style() const
{
    return m_style;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setStyle(SpinnerStyle v)
{
    if (m_style == v)
        return;
    m_style = v;
    m_frameIndex = 0;
    emit styleChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSpinner::interval() const
{
    return m_interval;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setInterval(int v)
{
    if (v < 1)
        v = 1;
    if (m_interval == v)
        return;
    m_interval = v;
    if (m_running)
        m_timer->start(m_interval);
    emit intervalChanged();
}

// -----------------------------------------------------------------------------

int TuiSpinner::fg() const
{
    return m_fg;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setFg(int v)
{
    if (m_fg == v)
        return;
    m_fg = v;
    emit fgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

int TuiSpinner::bg() const
{
    return m_bg;
}

// -----------------------------------------------------------------------------

void TuiSpinner::setBg(int v)
{
    if (m_bg == v)
        return;
    m_bg = v;
    emit bgChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

void TuiSpinner::advance()
{
    m_frameIndex = (m_frameIndex + 1) % frameSetFor(m_style).count;
    emit frameIndexChanged();
    scheduleRender();
}

// -----------------------------------------------------------------------------

TuiItem* TuiSpinner::createDefaultAppearance()
{
    return new TuiSpinnerAppearance(this);
}

// -----------------------------------------------------------------------------

void TuiSpinner::paint(tui::CellBuffer& buf, tui::ColorTier)
{
    if (m_appearance)
        return;
    if (!isVisible())
        return;

    FrameSet fs = frameSetFor(m_style);
    int idx = m_frameIndex % fs.count;
    QString frame = QString::fromUtf8(fs.frames[idx]);

    tui::Style base = themed(tui::Role::Base, m_fg, m_bg);
    tui::Style acc  = secondaryStyle(tui::Role::Accent, base);
    beginPaint(buf)->text(0, 0, frame, acc.fg, acc.bg, uint8_t(acc.attrs));
}

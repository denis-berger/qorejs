#pragma once

#include "tui_item.h"
#include "tui/render/ansi_emitter.h"
#include "tui/render/cell_buffer.h"

#include <memory>

#include <QSocketNotifier>
#include <QTimer>

class RawMode;

class TuiScreen : public TuiItem {
    Q_OBJECT

public:
    explicit TuiScreen(QObject* parent = nullptr);
    ~TuiScreen() override;

    void componentComplete() override;

    void scheduleRender();

    // Debug: return the current cell buffer as plain-text rows (no ANSI).
    // Wide continuations are skipped; trailing spaces trimmed per row.
    Q_INVOKABLE QString inspect() const;

private:
    void doRender();
    void paintTree(TuiItem* item);
    void applyAttachedPropsTree(TuiItem* item);
    void onStdinReady();

    std::unique_ptr<RawMode>     m_rawMode;
    tui::CellBuffer              m_buffer;
    tui::ColorTier               m_tier = tui::ColorTier::Ansi16;
    bool                         m_renderPending = false;
    QSocketNotifier*             m_stdinNotifier = nullptr;
    static TuiScreen*            s_active;
};

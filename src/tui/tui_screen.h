#pragma once

#include "tui_item.h"
#include "tui/input/key_parser.h"
#include "tui/render/ansi_emitter.h"
#include "tui/render/cell_buffer.h"

#include <memory>

#include <QSocketNotifier>
#include <QTimer>

class RawMode;

class TuiScreen : public TuiItem {
    Q_OBJECT
    Q_PROPERTY(int lastKey READ lastKey NOTIFY lastKeyChanged)
    Q_PROPERTY(int lastModifiers READ lastModifiers NOTIFY lastModifiersChanged)
    Q_PROPERTY(QString lastText READ lastText NOTIFY lastTextChanged)
    Q_PROPERTY(bool diffEnabled READ diffEnabled WRITE setDiffEnabled NOTIFY diffEnabledChanged)

public:
    explicit TuiScreen(QObject* parent = nullptr);
    ~TuiScreen() override;

    void componentComplete() override;

    void scheduleRender();

    Q_INVOKABLE QString inspect() const;
    Q_INVOKABLE QString lastOutputString() const;

    int  lastKey() const { return m_lastKey; }
    int  lastModifiers() const { return m_lastModifiers; }
    QString lastText() const { return m_lastText; }

    bool diffEnabled() const { return m_diffEnabled; }
    void setDiffEnabled(bool v);

    // Focus management — called by TuiItem.
    void requestFocus(TuiItem* item);
    void focusNext();
    void focusPrevious();

signals:
    void keyPressed(int key, const QString& text);
    void interrupted();
    void lastKeyChanged();
    void lastModifiersChanged();
    void lastTextChanged();
    void diffEnabledChanged();

private:
    void doRender();
    void paintTree(TuiItem* item);
    void applyAttachedPropsTree(TuiItem* item);
    void onStdinReady();
    void onEscapeTimeout();

    void dispatchKeyEvent(const tui::KeyEvent& ev);
    void collectFocusableItems(TuiItem* root, QVector<TuiItem*>& out);
    void setFocusedItem(TuiItem* item);
    void grantInitialFocus();

    std::unique_ptr<RawMode>     m_rawMode;
    tui::CellBuffer              m_buffer;
    tui::CellBuffer              m_frontBuffer;
    tui::ColorTier               m_tier = tui::ColorTier::Ansi16;
    bool                         m_diffEnabled = true;
    bool                         m_renderPending = false;
    QSocketNotifier*             m_stdinNotifier = nullptr;
    static TuiScreen*            s_active;

    tui::KeyParser               m_keyParser;
    QByteArray                   m_lastOutput;
    QTimer*                      m_escapeTimer = nullptr;
    TuiItem*                     m_focusedItem = nullptr;
    int                          m_lastKey = 0;
    int                          m_lastModifiers = 0;
    QString                      m_lastText;
    bool                         m_dispatching = false;
};

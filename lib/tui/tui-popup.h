#pragma once

#include "tui-item.h"

// Floating overlay / modal dialog.  A Popup is declared inside a Screen like
// any other item but does NOT take part in its parent's flex layout: while
// open it is centered in the terminal and painted on top of the whole tree by
// the screen's overlay pass.  When modal (the default) it captures focus and
// blocks key/mouse input to the content behind it; Escape and click-outside
// closers are opt-in.  Overlays require a fullscreen Screen (not InlineRegion).
class TuiPopup : public TuiItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Popup)

    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)
    Q_PROPERTY(bool modal READ modal WRITE setModal NOTIFY modalChanged)
    Q_PROPERTY(bool closeOnEscape READ closeOnEscape WRITE setCloseOnEscape NOTIFY closeOnEscapeChanged)
    Q_PROPERTY(bool closeOnClickOutside READ closeOnClickOutside WRITE setCloseOnClickOutside NOTIFY closeOnClickOutsideChanged)
    Q_PROPERTY(bool dim READ dim WRITE setDim NOTIFY dimChanged)

public:
    explicit TuiPopup(QObject* parent = nullptr);

    bool isOpen() const { return m_open; }
    void setOpen(bool v);
    bool modal() const { return m_modal; }
    void setModal(bool v);
    bool closeOnEscape() const { return m_closeOnEscape; }
    void setCloseOnEscape(bool v);
    bool closeOnClickOutside() const { return m_closeOnClickOutside; }
    void setCloseOnClickOutside(bool v);
    bool dim() const { return m_dim; }
    void setDim(bool v);

    Q_INVOKABLE void close()  { setOpen(false); }
    Q_INVOKABLE void toggle() { setOpen(!m_open); }

    bool isOverlay() const override { return true; }
    void componentComplete() override;
    void applyLayoutResults() override;

signals:
    void openChanged();
    void modalChanged();
    void closeOnEscapeChanged();
    void closeOnClickOutsideChanged();
    void dimChanged();
    void opened();
    void closed();

private:
    void doOpen();
    void doClose();

    bool m_open = false;
    bool m_modal = true;
    bool m_closeOnEscape = true;
    bool m_closeOnClickOutside = false;
    bool m_dim = true;
    bool m_ready = false;
};

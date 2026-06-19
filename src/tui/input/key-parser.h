#pragma once

#include "key.h"

#include <QVector>

#include <cstdint>

namespace tui {

class KeyParser {
public:
    enum State { StIdle, StEscape, StCsiParam, StCsiIntermed, StUtf8 };

    void feed(const char* data, size_t len);
    bool hasEvent() const;
    KeyEvent nextEvent();

    bool hasMouseEvent() const;
    MouseEvent nextMouseEvent();

    State state() const { return m_state; }

    // Flush a pending escape as a standalone KeyEscape.  Called by the
    // escape-timeout timer when the parser has been sitting in the Escape
    // state for long enough to rule out a multi-byte sequence.
    void flushEscape();

private:
    void emitEvent(const KeyEvent& ev);
    void handleByte(uint8_t b);
    void dispatchCsi(uint8_t finalByte);
    void handleSs3(uint8_t finalByte);
    void dispatchMouse(bool press);

    State            m_state = StIdle;

    // Accumulated CSI parameter bytes (digits and semicolons, 0x30–0x3F).
    uint8_t          m_csiParams[16] = {};
    int              m_csiParamCount = 0;

    // UTF-8 multibyte accumulator.
    uint32_t         m_utf8Accum = 0;
    int              m_utf8Remaining = 0;

    // Pending SS3 byte (after ESC O, next byte is the final).
    bool             m_ss3Pending = false;

    // SGR mouse sequence detected (first CSI param was '<').
    bool             m_mousePending = false;

    // Completed events queue.
    QVector<KeyEvent> m_events;
    QVector<MouseEvent> m_mouseEvents;
};

} // namespace tui

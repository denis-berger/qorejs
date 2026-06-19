#include "key-parser.h"

namespace tui {

// -----------------------------------------------------------------------------

void KeyParser::feed(const char* data, size_t len)
{
    for (size_t i = 0; i < len; ++i)
        handleByte(static_cast<uint8_t>(data[i]));
}

// -----------------------------------------------------------------------------

bool KeyParser::hasEvent() const
{
    return !m_events.isEmpty();
}

// -----------------------------------------------------------------------------

KeyEvent KeyParser::nextEvent()
{
    return m_events.takeFirst();
}

// -----------------------------------------------------------------------------

void KeyParser::emitEvent(const KeyEvent& ev)
{
    m_events.append(ev);
}

// -----------------------------------------------------------------------------

bool KeyParser::hasMouseEvent() const
{
    return !m_mouseEvents.isEmpty();
}

// -----------------------------------------------------------------------------

MouseEvent KeyParser::nextMouseEvent()
{
    return m_mouseEvents.takeFirst();
}

// -----------------------------------------------------------------------------

void KeyParser::flushEscape()
{
    if (m_state == StEscape) {
        emitEvent(KeyEvent(Escape, NoMod, {}));
        m_state = StIdle;
    }
}

// -----------------------------------------------------------------------------

void KeyParser::handleByte(uint8_t b)
{
    switch (m_state) {
    case StIdle:
        if (b == 0x1B) {
            m_state = StEscape;
        } else if (b >= 0x20 && b <= 0x7E) {
            int mod = NoMod;
            if ((b >= 'A' && b <= 'Z') ||
                QByteArrayView("!@#$%^&*()_+{}|:\"<>?~").contains(char(b)))
                mod = Shift;
            emitEvent(KeyEvent(static_cast<Key>(b), mod, QChar(b)));
        } else if (b >= 0x01 && b <= 0x1A) {
            if (b == 0x09)
                emitEvent(KeyEvent(Tab, NoMod, {}));
            else if (b == 0x0D)
                emitEvent(KeyEvent(Enter, NoMod, {}));
            else if (b == 0x08)
                emitEvent(KeyEvent(Backspace, NoMod, {}));
            else
                emitEvent(KeyEvent(static_cast<Key>(b), Ctrl,
                               QChar(static_cast<char16_t>(b + 0x40))));
        } else if (b == 0x7F) {
            emitEvent(KeyEvent(Backspace, NoMod, {}));
        } else if (b >= 0xC0) {
            if ((b & 0xE0) == 0xC0) {
                m_utf8Accum = b & 0x1F;
                m_utf8Remaining = 1;
            } else if ((b & 0xF0) == 0xE0) {
                m_utf8Accum = b & 0x0F;
                m_utf8Remaining = 2;
            } else if ((b & 0xF8) == 0xF0) {
                m_utf8Accum = b & 0x07;
                m_utf8Remaining = 3;
            } else {
                break;
            }
            m_state = StUtf8;
        }
        break;

    case StEscape:
        if (b == '[') {
            m_csiParamCount = 0;
            m_ss3Pending = false;
            m_mousePending = false;
            m_state = StCsiParam;
        } else if (b == 'O') {
            m_ss3Pending = true;
            m_csiParamCount = 0;
            m_state = StCsiParam;
        } else if (b >= 0x20 && b <= 0x7E) {
            m_state = StIdle;
            handleByte(b);
            if (!m_events.isEmpty()) {
                auto& ev = m_events.last();
                ev.modifiers |= Alt;
            }
        } else if (b >= 0x01 && b <= 0x1A) {
            m_state = StIdle;
            handleByte(b);
            if (!m_events.isEmpty()) {
                auto& ev = m_events.last();
                ev.modifiers |= Alt;
            }
        } else if (b == 0x1B) {
            emitEvent(KeyEvent(Escape, NoMod, {}));
        } else {
            m_state = StIdle;
        }
        break;

    case StCsiParam:
        if (m_ss3Pending && b >= 0x40 && b <= 0x7E) {
            m_ss3Pending = false;
            m_state = StIdle;
            handleSs3(b);
            break;
        }
        if (b == '<' && m_csiParamCount == 0) {
            m_mousePending = true;
            break;
        }
        if (b >= 0x30 && b <= 0x3F) {
            if (m_csiParamCount < 16)
                m_csiParams[m_csiParamCount++] = b;
        } else if (b >= 0x20 && b <= 0x2F) {
            m_state = StCsiIntermed;
        } else if (b >= 0x40 && b <= 0x7E) {
            m_state = StIdle;
            if (m_mousePending) {
                m_mousePending = false;
                dispatchMouse(b == 'M');
            } else {
                dispatchCsi(b);
            }
        } else {
            m_state = StIdle;
        }
        break;

    case StCsiIntermed:
        if (b >= 0x20 && b <= 0x2F) {
            // Accumulate intermediate bytes — not used, just skip.
        } else if (b >= 0x40 && b <= 0x7E) {
            m_state = StIdle;
            dispatchCsi(b);
        } else {
            m_state = StIdle;
        }
        break;

    case StUtf8:
        if ((b & 0xC0) == 0x80) {
            m_utf8Accum = (m_utf8Accum << 6) | (b & 0x3F);
            if (--m_utf8Remaining == 0) {
                m_state = StIdle;
                QString text;
                text.append(QChar::fromUcs4(m_utf8Accum));
                emitEvent(KeyEvent(static_cast<Key>(m_utf8Accum), NoMod, text));
            }
        } else {
            m_state = StIdle;
        }
        break;
    }
}

// -----------------------------------------------------------------------------

void KeyParser::dispatchCsi(uint8_t finalByte)
{
    int params[4] = {};
    int paramCount = 0;
    int current = -1;
    for (int i = 0; i < m_csiParamCount; ++i) {
        uint8_t c = m_csiParams[i];
        if (c == ';') {
            if (paramCount < 4)
                params[paramCount++] = (current < 0) ? 0 : current;
            current = -1;
        } else if (c >= '0' && c <= '9') {
            if (current < 0)
                current = 0;
            current = current * 10 + (c - '0');
        }
    }
    if (paramCount < 4)
        params[paramCount++] = (current < 0) ? 0 : current;

    int mods = NoMod;
    if (paramCount >= 2 && params[1] > 1) {
        static const int modMap[] = {
            Shift,
            Alt,
            Shift | Alt,
            Ctrl,
            Shift | Ctrl,
            Ctrl | Alt,
            Shift | Ctrl | Alt,
        };
        int idx = params[1] - 2;
        if (idx >= 0 && idx < 7)
            mods = modMap[idx];
    }

    auto emitKey = [&](Key k) {
        emitEvent(KeyEvent(k, mods, {}));
    };

    if (finalByte == 'Z') {
        emitEvent(KeyEvent(Tab, Shift, {}));
        return;
    }

    switch (finalByte) {
    case 'A': emitKey(Up);       return;
    case 'B': emitKey(Down);     return;
    case 'C': emitKey(Right);    return;
    case 'D': emitKey(Left);     return;
    case 'H': emitKey(Home);     return;
    case 'F': emitKey(End);      return;
    case 'P': emitKey(F1);       return;
    case 'Q': emitKey(F2);       return;
    case 'R': emitKey(F3);       return;
    case 'S': emitKey(F4);       return;
    default:
        break;
    }

    if (finalByte == '~') {
        switch (params[0]) {
        case 2:  emitKey(Insert);  return;
        case 3:  emitKey(Delete);  return;
        case 5:  emitKey(PageUp);  return;
        case 6:  emitKey(PageDown); return;
        case 11: emitKey(F1);      return;
        case 12: emitKey(F2);      return;
        case 13: emitKey(F3);      return;
        case 14: emitKey(F4);      return;
        case 15: emitKey(F5);      return;
        case 17: emitKey(F6);      return;
        case 18: emitKey(F7);      return;
        case 19: emitKey(F8);      return;
        case 20: emitKey(F9);      return;
        case 21: emitKey(F10);     return;
        case 23: emitKey(F11);     return;
        case 24: emitKey(F12);     return;
        default:
            break;
        }
    }
}

// -----------------------------------------------------------------------------

void KeyParser::handleSs3(uint8_t finalByte)
{
    switch (finalByte) {
    case 'P': emitEvent(KeyEvent(F1, NoMod, {})); break;
    case 'Q': emitEvent(KeyEvent(F2, NoMod, {})); break;
    case 'R': emitEvent(KeyEvent(F3, NoMod, {})); break;
    case 'S': emitEvent(KeyEvent(F4, NoMod, {})); break;
    default:
        break;
    }
}

// -----------------------------------------------------------------------------

void KeyParser::dispatchMouse(bool press)
{
    // SGR mouse: ESC[<Cb;Cx;CyM or ESC[<Cb;Cx;Cym
    // Cb encodes: bits 0-1 = button (0=left,1=middle,2=right),
    //             bit 2 = shift, bit 3 = meta, bit 4 = ctrl,
    //             bit 5 = scroll (64+button: 4=up,5=down),
    //             bit 6 = movement.
    int params[4] = {};
    int paramCount = 0;
    int current = -1;
    for (int i = 0; i < m_csiParamCount; ++i) {
        uint8_t c = m_csiParams[i];
        if (c == ';') {
            if (paramCount < 4)
                params[paramCount++] = (current < 0) ? 0 : current;
            current = -1;
        } else if (c >= '0' && c <= '9') {
            if (current < 0)
                current = 0;
            current = current * 10 + (c - '0');
        }
    }
    if (paramCount < 4)
        params[paramCount++] = (current < 0) ? 0 : current;

    if (paramCount < 3)
        return;

    int cb = params[0];
    int col = params[1] - 1; // SGR is 1-based
    int row = params[2] - 1;

    MouseEvent ev;
    ev.col = col;
    ev.row = row;
    ev.modifiers = NoMod;
    if (cb & 4)
        ev.modifiers |= Shift;
    if (cb & 8)
        ev.modifiers |= Alt;
    if (cb & 16)
        ev.modifiers |= Ctrl;

    int buttonBits = cb & 3;
    bool isScroll  = (cb & 64) != 0;
    bool isMove    = (cb & 32) != 0;

    if (isScroll) {
        ev.button = (buttonBits == 0) ? 4 : 5; // 4=scroll up, 5=scroll down
        ev.action = (buttonBits == 0) ? MouseScrollUp : MouseScrollDown;
    } else if (isMove) {
        ev.button = buttonBits;
        ev.action = MouseMove;
    } else if (press) {
        ev.button = buttonBits;
        ev.action = MousePress;
    } else {
        ev.button = buttonBits;
        ev.action = MouseRelease;
    }

    m_mouseEvents.append(ev);
}

} // namespace tui

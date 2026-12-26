#include "key-parser.h"

#include <QByteArrayView>

namespace tui {

// -----------------------------------------------------------------------------

void KeyParser::feed(const char* data, size_t len)
{
    for (size_t i = 0; i < len; ++i)
        handleByte(static_cast<uint8_t>(data[i]));
}

// -----------------------------------------------------------------------------

void KeyParser::emitKey(Key key, int modifiers, const QString& text)
{
    m_events.append(KeyEvent(key, modifiers | m_heldModifiers, text));
    m_heldModifiers = NoMod;
}

// -----------------------------------------------------------------------------

bool KeyParser::escapePending() const
{
    return m_state == Esc || m_state == Ss3 ||
           (m_state == Csi && m_csiParamCount == 0 && !m_mouse);
}

// -----------------------------------------------------------------------------

void KeyParser::flushEscape()
{
    if (!escapePending())
        return;
    const State state = m_state;
    m_state = Idle;
    if (state == Esc)
        emitKey(Escape);
    else if (state == Ss3)
        emitKey(Key('O'), Shift | Alt, QStringLiteral("O"));
    else
        emitKey(Key('['), Alt, QStringLiteral("["));
}

// -----------------------------------------------------------------------------

void KeyParser::handleByte(uint8_t b)
{
    switch (m_state) {
    case Idle:
        handleIdle(b);
        break;

    case Esc:
        if (b == '[') {
            m_csiParamCount = 0;
            m_mouse = false;
            m_state = Csi;
        } else if (b == 'O') {
            m_state = Ss3;
        } else if (b == 0x1B) {
            emitKey(Escape);
        } else {
            m_state = Idle;
            m_heldModifiers = Alt;
            handleIdle(b);
        }
        break;

    case Ss3:
        if (b >= '0' && b <= ';')
            break;                      // a modifier, which some terminals put here
        if (!handleSs3(b)) {
            flushEscape();              // it was Alt+O after all
            handleIdle(b);
        }
        break;

    case Csi:
        if (m_csiParamCount == 0 && !m_mouse && (b == '<' || b == '[')) {
            if (b == '<')
                m_mouse = true;
            else
                m_state = LinuxFn;
        } else if (b >= 0x30 && b <= 0x3F) {
            if (m_csiParamCount < kMaxParamBytes)
                m_csiParams[m_csiParamCount] = b;
            if (m_csiParamCount <= kMaxParamBytes)
                ++m_csiParamCount;
        } else if (b >= 0x20 && b <= 0x2F) {
            m_state = CsiIntermed;
        } else {
            m_state = Idle;
            if (b < 0x40 || b > 0x7E)
                handleIdle(b);          // broken off: the byte is one of its own
            else if (m_csiParamCount > kMaxParamBytes)
                break;
            else if (m_mouse)
                dispatchMouse(b == 'M');
            else
                dispatchCsi(b);
        }
        break;

    case CsiIntermed:
        // No key has one. To the end of the sequence, then.
        if (b >= 0x20 && b <= 0x3F)
            break;
        m_state = Idle;
        if (b < 0x40 || b > 0x7E)
            handleIdle(b);
        break;

    case LinuxFn:
        m_state = Idle;
        if (b >= 'A' && b <= 'E')
            emitKey(Key(F1 + (b - 'A')));
        else
            handleIdle(b);
        break;

    case Utf8:
        switch (m_utf8.feed(b)) {
        case Utf8Decoder::More:
            break;
        case Utf8Decoder::Ready: {
            m_state = Idle;
            const uint32_t cp = m_utf8.codepoint();
            if (cp >= 0xA0)             // below are the C1 controls, no keys
                emitKey(Key(cp), NoMod, QString(QChar::fromUcs4(cp)));
            m_heldModifiers = NoMod;
            break;
        }
        case Utf8Decoder::Refused:
            m_state = Idle;
            m_heldModifiers = NoMod;
            handleIdle(b);
            break;
        }
        break;
    }
}

// -----------------------------------------------------------------------------

// A byte that is not part of a sequence. After ESC it comes with Alt held.
void KeyParser::handleIdle(uint8_t b)
{
    if (b == 0x1B) {
        m_heldModifiers = NoMod;
        m_state = Esc;
    } else if (b >= 0x80) {
        if (m_utf8.feed(b) == Utf8Decoder::More)
            m_state = Utf8;
        else
            m_heldModifiers = NoMod;
    } else if (b == 0x7F || b == 0x08) {
        emitKey(Backspace);
    } else if (b == 0x09) {
        emitKey(Tab);
    } else if (b == 0x0D) {
        emitKey(Enter);
    } else if (b == 0x00) {
        emitKey(Null, Ctrl);            // Ctrl+Space, not a Space that ticks a box
    } else if (b < 0x20) {
        emitKey(Key(b), Ctrl, QString(QChar(char16_t(b + 0x40))));
    } else {
        int modifiers = NoMod;
        if ((b >= 'A' && b <= 'Z') ||
            QByteArrayView("!@#$%^&*()_+{}|:\"<>?~").contains(char(b)))
            modifiers = Shift;
        emitKey(Key(b), modifiers, QString(QChar(b)));
    }
}

// -----------------------------------------------------------------------------

// Cursor and function keys with one letter, the same in CSI and SS3 form.
static Key letterKey(uint8_t finalByte)
{
    switch (finalByte) {
    case 'A': return Up;
    case 'B': return Down;
    case 'C': return Right;
    case 'D': return Left;
    case 'H': return Home;
    case 'F': return End;
    case 'P': return F1;
    case 'Q': return F2;
    case 'R': return F3;
    case 'S': return F4;
    default:  return Null;
    }
}

// -----------------------------------------------------------------------------

// The keys a terminal sends as ESC O and a letter: F1 to F4, and in the application
// modes a program may have left on, the cursor keys and the keypad. False: no such key.
bool KeyParser::handleSs3(uint8_t finalByte)
{
    Key key = letterKey(finalByte);
    QString text;
    if (key == Null) {
        if (finalByte == 'M') {
            key = Enter;
        } else if (finalByte >= 'j' && finalByte <= 'y') {   // * + , - . / 0 ... 9
            key  = Key(finalByte - 0x40);
            text = QChar(finalByte - 0x40);
        } else {
            return false;
        }
    }
    m_state = Idle;
    emitKey(key, NoMod, text);
    return true;
}

// -----------------------------------------------------------------------------

int KeyParser::parseParams(int (&params)[4]) const
{
    int count = 0;
    for (int i = 0; i < m_csiParamCount; ++i) {
        const uint8_t c = m_csiParams[i];
        if (c == ';') {
            if (++count == 4)
                return 4;
        } else if (c >= '0' && c <= '9') {
            params[count] = qMin(params[count] * 10 + (c - '0'), 99999);
        }
    }
    return count + 1;
}

// -----------------------------------------------------------------------------

void KeyParser::dispatchCsi(uint8_t finalByte)
{
    if (finalByte == 'Z') {
        emitKey(Tab, Shift);
        return;
    }

    int params[4] = {};
    parseParams(params);

    // xterm's encoding: 1 + shift + 2 * alt + 4 * ctrl
    int modifiers = NoMod;
    if (params[1] >= 2 && params[1] <= 8) {
        const int held = params[1] - 1;
        modifiers = (held & 1 ? Shift : 0) | (held & 2 ? Alt : 0) | (held & 4 ? Ctrl : 0);
    }

    Key key = letterKey(finalByte);
    if (finalByte == '~') {
        switch (params[0]) {
        case 1:  case 7:  key = Home;     break;
        case 4:  case 8:  key = End;      break;
        case 2:           key = Insert;   break;
        case 3:           key = Delete;   break;
        case 5:           key = PageUp;   break;
        case 6:           key = PageDown; break;
        case 11: case 12: case 13: case 14: case 15:
            key = Key(F1 + (params[0] - 11));
            break;
        case 17: case 18: case 19: case 20: case 21:
            key = Key(F6 + (params[0] - 17));
            break;
        case 23: case 24:
            key = Key(F11 + (params[0] - 23));
            break;
        default:
            break;
        }
    }
    if (key != Null)
        emitKey(key, modifiers);
}

// -----------------------------------------------------------------------------

void KeyParser::dispatchMouse(bool press)
{
    // SGR mouse: ESC[<Cb;Cx;CyM, or m for a release. In Cb:
    //   bits 0-1  the button, 0 left, 1 middle, 2 right
    //   bits 2-4  shift, alt, ctrl
    //   bit 5     the mouse moved
    //   bit 6     the wheel, with bits 0-1: 0 up, 1 down, 2 left, 3 right
    //   bit 7     a further button (back, forward)
    int params[4] = {};
    if (parseParams(params) < 3)
        return;

    const int cb      = params[0];
    const int button  = cb & 3;
    const bool isWheel = cb & 64;
    // There is no event for the further buttons, nor for the wheel sideways.
    if (cb >= 128 || (isWheel && (button > 1 || !press)))
        return;

    MouseEvent ev;
    ev.col = qMax(0, params[1] - 1);    // SGR counts from 1
    ev.row = qMax(0, params[2] - 1);
    ev.modifiers = (cb & 4 ? Shift : 0) | (cb & 8 ? Alt : 0) | (cb & 16 ? Ctrl : 0);
    if (isWheel) {
        ev.button = 4 + button;
        ev.action = button == 0 ? MouseScrollUp : MouseScrollDown;
    } else {
        ev.button = button;
        ev.action = (cb & 32) ? MouseMove : press ? MousePress : MouseRelease;
    }
    m_events.append(ev);
}

} // namespace tui

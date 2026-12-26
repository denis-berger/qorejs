#pragma once

#include "key.h"

#include "tui/render/utf8-decoder.h"

#include <QList>

#include <cstdint>
#include <variant>

namespace tui {

using InputEvent = std::variant<KeyEvent, MouseEvent>;

// KeyParser — the bytes a terminal sends, taken apart into keys and mouse events, in
// the order they came. The terminal is any there is: what it sends for one key depends
// on it (`ESC[H`, `ESC[1~`, `ESC[7~` and `ESC O H` are all Home).
class KeyParser {
public:
    void feed(const char* data, size_t len);

    bool hasEvent() const { return !m_events.isEmpty(); }
    InputEvent nextEvent() { return m_events.takeFirst(); }

    // What came so far is a key of its own (Escape, Alt+O, Alt+[) or the start of a
    // sequence. Only time can tell: call flushEscape() when nothing follows.
    bool escapePending() const;
    void flushEscape();

private:
    enum State {
        Idle,
        Esc,         // after ESC
        Csi,         // after ESC [
        CsiIntermed, // after a byte 0x20-0x2F in it
        LinuxFn,     // after ESC [ [, which the Linux console sends for F1 to F5
        Ss3,         // after ESC O
        Utf8,
    };

    void handleByte(uint8_t b);
    void handleIdle(uint8_t b);
    bool handleSs3(uint8_t finalByte);
    void dispatchCsi(uint8_t finalByte);
    void dispatchMouse(bool press);
    void emitKey(Key key, int modifiers = NoMod, const QString& text = {});

    // The parameters of the CSI sequence, a missing one is 0. Returns how many.
    int parseParams(int (&params)[4]) const;

    State       m_state = Idle;
    Utf8Decoder m_utf8;
    int         m_heldModifiers = NoMod;   // Alt, for the byte after ESC

    // The parameter bytes of a CSI sequence, digits and semicolons.
    static constexpr int kMaxParamBytes = 24;
    uint8_t m_csiParams[kMaxParamBytes] = {};
    int     m_csiParamCount = 0;           // beyond kMaxParamBytes: too long, ignored
    bool    m_mouse = false;               // the sequence started with ESC [ <

    QList<InputEvent> m_events;
};

} // namespace tui

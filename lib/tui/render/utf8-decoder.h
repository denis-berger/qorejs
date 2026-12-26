#pragma once

#include <cstdint>

namespace tui {

// Utf8Decoder — UTF-8 one byte at a time, for the two parsers that read a
// terminal's byte stream (KeyParser, VtParser). A form that is longer than it needs
// to be is not taken for the character it would mean: `C0 9B` is not ESC.
class Utf8Decoder {
public:
    enum Result {
        More,      // the byte is taken, the character is not complete
        Ready,     // the byte is taken, codepoint() is the character
        Refused,   // the byte is not taken: it starts nothing, or ends the
                   // unfinished sequence, which is dropped
    };

    // Inside a sequence.
    bool active() const { return m_remaining > 0; }

    // For a byte >= 0x80, or any byte while active().
    Result feed(uint8_t b)
    {
        if (m_remaining > 0) {
            if ((b & 0xC0) != 0x80) {
                m_remaining = 0;
                return Refused;
            }
            m_value = (m_value << 6) | (b & 0x3F);
            if (--m_remaining > 0)
                return More;
            if (m_value < m_least || m_value > 0x10FFFF || (m_value >= 0xD800 && m_value < 0xE000))
                m_value = kReplacement;
            return Ready;
        }
        if ((b & 0xE0) == 0xC0)
            begin(b & 0x1F, 1, 0x80);
        else if ((b & 0xF0) == 0xE0)
            begin(b & 0x0F, 2, 0x800);
        else if ((b & 0xF8) == 0xF0)
            begin(b & 0x07, 3, 0x10000);
        else
            return Refused;
        return More;
    }

    uint32_t codepoint() const { return m_value; }

private:
    static constexpr uint32_t kReplacement = 0xFFFD;

    void begin(uint32_t bits, int remaining, uint32_t least)
    {
        m_value     = bits;
        m_remaining = remaining;
        m_least     = least;
    }

    uint32_t m_value     = 0;
    uint32_t m_least     = 0;   // the smallest value that needs this many bytes
    int      m_remaining = 0;
};

} // namespace tui

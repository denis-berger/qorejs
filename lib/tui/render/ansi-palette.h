#pragma once

#include <cstdint>

namespace tui {

// The 16 colors of a terminal as xterm shows them, normal 0-7 and bright 8-15. The
// Terminal widget stores a color as RGB, the emitter finds the number again.
inline constexpr uint32_t kAnsi16[16] = {
    0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
    0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff,
};

} // namespace tui

#pragma once

#include <QtGlobal>

// The part of the interface of SEGGER's J-Link library that this plugin calls
// (plans/done/022-rtt-terminal.md, "The ABI header").
//
// LICENSING: no SEGGER header, SDK or source is used, copied or redistributed here; this file is
// written from scratch, as the bindings of `pylink` are. `libjlinkarm.so` is opened at run time
// from the user's own installation, under whatever licence SEGGER granted them. J-Link software is
// licensed separately and is typically restricted to genuine SEGGER hardware.
//
// Types only, nothing `extern`: this header cannot make the plugin link the library. Plain C calls,
// Linux only; Windows would need __stdcall.

namespace jlink {

using U8  = quint8;
using U32 = quint32;
using I32 = qint32;

// --- Connection lifecycle ---------------------------------------------------

// For the library's own messages. Always installed: it prints them to stdout otherwise, into the
// middle of a TUI.
using LogCallback = void (*)(const char* msg);

// NULL on success, else a static text. In older libraries it returns nothing, and this is garbage:
// IsOpen() tells whether it worked, and the text is read for the message only, from version 5.00 on
// and with a bound.
using FnOpenEx        = const char* (*)(LogCallback logCb, LogCallback errorCb);
using FnClose         = void  (*)();
using FnIsOpen        = I32   (*)();
using FnIsConnected   = I32   (*)();
using FnExecCommand   = I32   (*)(const char* cmd, char* errBuf, int bufSize);
using FnTifSelect     = I32   (*)(I32 interface);   // 0 = JTAG, 1 = SWD
using FnConnect       = I32   (*)();
using FnSetSpeed      = void  (*)(U32 khz);
using FnGetDllVersion = I32   (*)();                // e.g. 92401 for V9.24a
using FnSetLogFile    = void  (*)(const char* path);
using FnSetErrorOut   = void  (*)(LogCallback cb);
using FnSetWarnOut    = void  (*)(LogCallback cb);
using FnEmuGetNumDev  = I32   (*)();
using FnEmuSelectSN   = I32   (*)(U32 serialNumber);

// --- RTT terminal -----------------------------------------------------------

// For RTTERMINAL_Control. There is no struct here for GetDesc, its layout would be a guess.
enum RttCmd : U32 {
    RttCmdStart     = 0,
    RttCmdStop      = 1,
    RttCmdGetDesc   = 2,
    RttCmdGetNumBuf = 3,
    RttCmdGetStat   = 4,
};

// For Start, NULL makes the library search for the control block.
using FnRttControl = I32 (*)(U32 cmd, void* p);

// The number of bytes, negative for an error. More than bufSize means that this is not the interface
// we know: never read past the buffer.
using FnRttRead  = I32 (*)(U32 channel, char* buf, U32 bufSize);
using FnRttWrite = I32 (*)(U32 channel, const char* buf, U32 bufSize);

} // namespace jlink

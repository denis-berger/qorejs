#pragma once

#include <QtGlobal>

// Minimal declaration of the subset of SEGGER's J-Link DLL interface this
// plugin calls at runtime (plans/done/022-rtt-terminal.md § "The ABI header").
//
// LICENSING POSTURE: no SEGGER header, SDK or source is used, copied or
// redistributed here — this file is written from scratch, the same posture as
// the widely distributed `pylink` bindings. Nothing is linked at build time;
// `libjlinkarm.so` is located and opened at runtime from the user's own
// installation, under whatever licence SEGGER granted them. J-Link software is
// licensed separately and is typically restricted to genuine SEGGER hardware.
//
// Function-pointer TYPEDEFS only — deliberately nothing `extern`, so this
// header can never introduce a link-time dependency.
//
// Calling convention: plain C. Linux/ELF only; a Windows port needs a
// __stdcall review.

namespace jlink {

using U8  = quint8;
using U32 = quint32;
using I32 = qint32;

// --- Connection lifecycle ---------------------------------------------------

// Error/warn callbacks the DLL invokes with its own diagnostics. Installing
// these is a CORRECTNESS requirement, not a nicety: libjlinkarm otherwise
// prints to stdout, which a TUI shares with its own escape sequences (plan §D6).
using LogCallback = void (*)(const char* msg);

// Returns NULL on success, else a static error string. Older DLLs declared this
// `void`, in which case the return register holds garbage — so IsOpen() is the
// authoritative success test either way, and the string is read ONLY for an
// error message, only when GetDLLVersion() >= 50000, non-null and bounded.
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

// Commands for RTTERMINAL_Control. Only Start/Stop are used in the first
// landing; GetDesc's RttBufDesc struct layout is the single largest ABI guess
// in the design and is deliberately NOT declared here (plan open question 1) —
// the two-pane terminal needs no buffer descriptors.
enum RttCmd : U32 {
    RttCmdStart     = 0,
    RttCmdStop      = 1,
    RttCmdGetDesc   = 2,
    RttCmdGetNumBuf = 3,
    RttCmdGetStat   = 4,
};

// `p` is command-specific; for Start it may be NULL, meaning "auto-search for
// the control block", which is the common case and dodges any struct layout.
using FnRttControl = I32 (*)(U32 cmd, void* p);

// Both return the byte count actually transferred, or a negative error code.
// A return greater than bufSize is treated as fatal ABI drift by the caller —
// never index past the buffer.
using FnRttRead  = I32 (*)(U32 channel, char* buf, U32 bufSize);
using FnRttWrite = I32 (*)(U32 channel, const char* buf, U32 bufSize);

} // namespace jlink

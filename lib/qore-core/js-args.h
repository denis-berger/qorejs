#pragma once

#include "js-bytes.h"

class QIODevice;

// What a binding needs to know about its arguments; bytes are in js-bytes.h.

// A port number from a script. One outside 0..65535 throws a RangeError in the
// engine of `self`; the bare cast would turn 70000 into 4464.
std::optional<quint16> portArg(const QObject* self, int port);

// How much to ask `device` for when a script wants up to `max` bytes. Qt allocates all
// of it first, and a number the memory has no room for ends the process.
qint64 readSize(const QIODevice& device, qint64 max);

// device.write() of what a script gave; -1 when that is no bytes, with a TypeError.
qint64 writeArg(QIODevice& device, const QJSValue& data);

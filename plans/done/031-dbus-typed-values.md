# Qore.DBus — typed values, timeout, sender

Status: **decided** (2026-12-27), the recommendations of §6 were accepted. All four slices
done (2026-12-27), see the status record at the end.
From review finding R15-12 (`plans/030-global-review.md`).

## 1. Goal

Three things a script cannot do today:

1. Say which type a value inside a variant (`v`) has. The desktop notification service wants
   `urgency` as a byte and `image-data` as a struct; both cannot be sent.
2. Limit how long a call may take.
3. See who called an exported method, or who sent a signal. Without that a service on the system
   bus cannot refuse anybody.

The API follows Qt's, as everywhere: `QDBusVariant`, `setTimeout()`, `message()`.

## 2. Today, measured

Qt 6.8, private bus, a python peer that prints the types it gets.

| In an `a{sv}` | with the signature `a{sv}` | without a signature |
|---|---|---|
| `1` | `d` | `i` |
| `1.5` | `d` | `d` |
| text, bool, `ArrayBuffer` | `s`, `b`, `ay` | `s`, `b`, `ay` |
| `[1]` | `TypeError` | `av` |
| `{ b: 1 }` | `TypeError` | `a{sv}` |

- The same value goes out with two different types, and naming the signature makes less possible.
  Without one, computed whole numbers (`2.5 * 2`, `JSON.parse("5")`) are `i` too, `3e9` is `d`.
- A peer that does not answer: `call()` returns after 25.4 s with
  `org.freedesktop.DBus.Error.NoReply`. No timer ran in that time (0 of 254), so a terminal or web
  page stands still. `callAsync()` takes as long, but the script goes on.
- An exported function gets the declared arguments and nothing else.
- What Qt does with it (C++ probe):
  - `setTimeout(300)` ends `call()` and `asyncCall()` after 315 ms, with the same `NoReply`.
  - A byte or a struct in a `QVariantMap` arrives as `y` or `(iibay)` in the variant. A
    `QDBusVariant` in there arrives as a variant in a variant.
- A blocking call to the bus from inside an exported function works, so a function can look up the
  user of its caller before it answers.

## 3. API

### 3.1 `QDBusVariant` — a value with its type

```js
const { QDBusInterface, QDBusVariant } = require("qore:dbus");
const n = new QDBusInterface("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                             "org.freedesktop.Notifications");
n.call("Notify", ["backup", 0, "", "Disk full", "", [], {
    urgency:      new QDBusVariant(2, "y"),
    "image-data": new QDBusVariant([w, h, w * 4, true, 8, 4, pixels], "(iiibiiay)")
}, -1], "susssasa{sv}i");
```

- `new QDBusVariant(value, type)`: `type` is one complete D-Bus type, encoded as typed calls do it.
  Without `type` the value has its natural type. Qt's class takes only the value; the second
  argument is there because a JS number has no type.
- `variant()` gives the value back, `signature()` the type (`""` without one).
- Accepted wherever a `v` is written: calls with and without a signature, `out` values, properties,
  at any depth. As a whole argument without a signature it is a `v`.
- Where the type is not `v` (say `u`), a `QDBusVariant` is a `TypeError`.
- A wrong value or type throws when it is sent, not in the constructor. The message then says where
  it was: `argument 6 ('a{sv}'): key 'urgency': 300 is not an integral value in [0, 255] ...`.
- Decoding stays as it is: a variant arrives as its plain value.

### 3.2 Values without a type inside a `v`

One rule for both columns of §2, the right one: whole numbers in the range of an `i` are `i`, others
`d`, arrays `av`, objects `a{sv}`. This changes what a call with a signature sends for `1` in a `v`,
from `d` to `i` (decision 2).

### 3.3 `setTimeout()` / `timeout()`

```js
iface.setTimeout(2000);   // ms, for every later call() and callAsync() of this object
iface.timeout();          // 2000; -1 is the default of D-Bus, 25 s
```

- As in Qt it belongs to the object, not to the call. Who needs two limits makes two objects.
- -1 or 1 to 2147483647; anything else is a `RangeError`, like a timer interval.
- The error is `org.freedesktop.DBus.Error.NoReply`, through `lastErrorName()` or the callback.
- The peer is not told. It may still carry out what it was asked for; the docs have to say so.

### 3.4 `message()` — who is asking

```js
const obj = bus.exportObject("/io/example/power", {
    interface: "io.example.Power",
    methods: { Off: { call() {
        const who = obj.message().service();                          // ":1.42"
        const uid = dbus.call("GetConnectionUnixUser", [who], "s")[0];
        if (uid !== 0) throw { __dbusError: "org.freedesktop.DBus.Error.AccessDenied",
                               message: "root only" };
        powerOff();
    } } }
});
```

- On the handle of `exportObject()` and on the QML `DBusObject`. It is what `QDBusContext::message()`
  is in Qt: valid while one of the functions of the object runs (`call`, `get`, `set`), otherwise
  `null`.
- It returns a `QDBusMessage` with `service()`, `path()`, `interface()`, `member()` and
  `signature()`. The script may keep it, so an `async` method takes it at its start.
- `get()` also runs for `propertiesChanged()` and for `GetManagedObjects` of a root above;
  `message()` is `null` in the first case and the call to the root in the second.
- Signal callbacks get the message as a third argument, `cb(args, path, message)`, as a slot in Qt
  may take a `QDBusMessage` last.
- The name is given out by the bus and cannot be forged. The docs get the recipe above, and one for
  a client that goes away (`NameOwnerChanged`).

## 4. How

- **`dbus-marshal`**: `encode()` for `v` looks for a `JsDBusVariant` first, then goes to `natural()`.
  `natural()` learns the same.
  - Inside an `av` or `a{sv}` the bare value goes in, because Qt wraps each element itself (§2).
  - `encode()` has to count containers from now on. Up to now the signature limited the depth; with
    variants a value can contain itself, and the bus closes the connection of a sender that nests
    too deep.
  - The rule of R6-2 stays: work a value out in full before the first byte is written.
- **`JsDBusVariant`**, `JsDBusMessage`: small QObjects, owned by the script.
- **QML door**: `qoreml` has no `require`. To check first: whether `new` works there on a type of the
  module. If not, `DBusConnection` gets a function that makes one.
- **`message()`**: `JsDBusVirtualObject` keeps the current message in a scope guard around each call
  into the script, nested calls included.

## 5. Slices

Each with docs (`06-qore-namespace.md`) and tests that fail on the old code. The peer is python on a
private bus, as in `tests/test-dbus-binding.sh`.

1. **Typed values** (§3.1, §3.2). Every scalar, `ay`, a struct and a dict in a `v`; nested; a value
   that contains itself (`test-dbus-crash.sh`); as `out` value and as property. Then the BlueZ tests.
   New example `examples/dbus-notify.js`.
2. **Timeout** (§3.3), and `setInteractiveAuthorizationAllowed()`. A silent peer and 300 ms, `call()` and `callAsync()`; the next call after a
   timeout works; a late answer does no harm.
3. **Sender** (§3.4). Two peers at the same time, `async`, `set`, both `subscribe()`, `message()`
   after the function has returned.
4. **Own signals** (decision 4): `signals` in the descriptor, `emitSignal()`.

## 6. Decisions (all as recommended, 2026-12-27)

1. **Form of a typed value.** Recommended: `new QDBusVariant(value, type)`. The alternative
   `{ type: "y", value: 2 }` needs no class, but cannot be told from a dict with these two keys.
2. **`1` in a `v` becomes `i` also with a signature** (§3.2). Recommended, as a breaking change in
   the notes of 0.14. A peer that wants `d` for a whole number then needs `new QDBusVariant(1, "d")`.
   Nothing in `lib` or `app` sends a number in a `v`. Otherwise `d` stays, and only arrays and objects are
   added.
3. **`message()` on the object, or the message as an extra argument.** Recommended: on the object. An
   extra argument would come after the declared ones, where an `async` method has its reply handle:
   documented as the last argument, and `lib/bluez-agent.js` relies on it.
4. **Which of these gaps too?** Found while reading; none is in R15-12.
   - **Own signals.** An exported object can only send `PropertiesChanged`. A service that reports
     events cannot be written. Recommended as slice 4: `signals: { Alarm: "su" }` in the descriptor
     and `obj.emitSignal("Alarm", [text, code])`.
   - **Arrays of structs**, `a(sv)`. systemd wants them for `StartTransientUnit`. Refused because Qt
     has no metatype for them. A probe with `QDBusMetaType::registerCustomType()` and a placeholder
     type sent one correctly; it needs a fixed number of placeholders. Recommended: later, when
     something needs it.
   - **`setInteractiveAuthorizationAllowed()`**, so that polkit may ask for a password. Two lines, as
     in Qt. Recommended with slice 2.

Not planned: unix file descriptors (`h`), 64-bit numbers above 2^53, types for decoded values.

## Status record

**Slice 1, typed values (2026-12-27).** As in §3.1 and §3.2. Decided or found on the way:

- QML needs no function of its own: `new DBusVariant(value, type)` works under `qoreml` and `qorejs`.
- `ay` also takes a typed array (`Uint8Array`), as the other bindings do. It took an `ArrayBuffer`
  only.
- `new QDBusVariant(new QDBusVariant(1, "y"))` is a variant in a variant: the natural type of a
  `QDBusVariant` is `v`.
- An object or array without a type in a `v` was refused in a call with a signature and is now sent
  (`a{sv}`, `av`), so `{ b: {} }` in an `aa{sv}` is no error any more.

**Slice 2, timeout and polkit (2026-12-27).** As in §3.3, with `isInteractiveAuthorizationAllowed()`.
Found on the way:

- Qt's `callWithArgumentList()` never sends the authorization flag (6.8.2 and 6.12.1, checked in
  plain C++ and in its source), only the asynchronous call does. With the flag set, `call()` builds
  its message itself.
- `callAsync()` with a dot in the method name ended the process, since before this plan: `call()`
  cuts the name there, the asynchronous call of Qt does not, and libdbus aborts. Cut in both now.
- 0 is refused as a timeout, and so is a fraction below 1.

**Slice 3, the sender (2026-12-27).** As in §3.4: `message()` of an exported object and of a
`DBusObject`, and the message as third argument of both kinds of signal callback. It is a copy, so
an `async` method may keep it. Found on the way:

- A getter that runs for `propertiesChanged()` has nobody to answer: `message()` is null there, also
  when a method called it.
- A call to the own service runs inside the outer one, so the message is put back afterwards.
- A function that unregisters or drops its own object while it runs is safe (AddressSanitizer): V4
  deletes later, never within the call.
- 82000 signals: 2.9 s instead of 2.7 s, memory level at 38 MiB instead of 33.

**Slice 4, own signals (2026-12-27).** `signals: { Name: "signature" }` in the descriptor of
`exportObject()` and `obj.emitSignal(name, args)`, checked as a typed call and listed by
`Introspect`. The code that encodes arguments is now one function for calls and signals.

- In QML by `exportObject()` of the `DBusConnection`, as for properties: `DBusObject` has methods only.
- `InterfacesAdded` / `InterfacesRemoved` are still not sent by an ObjectManager on its own.

Left for later (§6): arrays of structs.

# Binary data

`QByteArray` (Qt's byte container) and JS `ArrayBuffer` are bridged
automatically by V4:

- **Reading:** a `Q_INVOKABLE` that returns `QByteArray` yields a JS
  `ArrayBuffer`. `ArrayBuffer.prototype.toString()` is overridden to return the
  bytes as a **UTF-8** string.
- **Writing:** what takes bytes (`write()`, `post()`, `addData()`, `Bytes.toHex()`, …)
  accepts an `ArrayBuffer`, a typed array, an array of byte values (0…255) or a
  string (as UTF-8). Anything else throws a `TypeError`.

```js
const hash = QCryptographicHash.hash(file.readAll(), QCryptographicHash.Sha256)
// hash is an ArrayBuffer; .toString() gives its UTF-8 view (raw bytes here)
print(Bytes.toHex(hash))        // hex string for display
```

Reading is V4's built-in `QByteArray` marshalling. An empty result is an empty
`ArrayBuffer`.

## When you actually get bytes

Most "give me bytes" APIs return an `ArrayBuffer`: `QFile.readAll()`,
`QProcess.readAllStandardOutput()`, `QUdpSocket.readDatagram()`,
`Crypto.randomBytes(n)`, `QCryptographicHash.result()`, `Bytes.fromBase64()`.
Treat the result as an `ArrayBuffer`; call `.toString()` for text, or hand it to
a byte helper.

## Byte helpers

The [`Bytes`](06-qore-namespace.md) singleton is the base64/hex/compress toolkit
— it replaces Python's `base64` / `binascii` / `zlib` and Node's
`Buffer.toString('base64')`:

```js
const b64 = Bytes.toBase64(data)          // ArrayBuffer or string → string
const back = Bytes.fromBase64(b64)        // string → ArrayBuffer (lenient)
const packed = Bytes.compress(data)       // Qt-framed zlib → ArrayBuffer
```

`Bytes.compress` / `uncompress` use Qt's length-prefixed zlib framing — they
round-trip with each other, but **not** with gzip or raw zlib streams.

## The `QStringList` caveat

Methods that return `QStringList` (`QDir.entryList`, `Fs.walk`, …) are **not**
`Array.isArray` — but they carry the full `Array.prototype` API. `.length`,
`.forEach`, `.map`, `.filter`, `.join`, `.indexOf` all work, and `.map()` /
`.filter()` return a real `Array`. So you can iterate/transform directly:

```js
const files = Fs.walk("/etc")
print(files.filter(function (f) { return f.endsWith(".conf") }).join("\n"))
```

Only reach for `Array.prototype.slice.call(list)` / `Array.from` when something
strictly checks `Array.isArray(list)` — the list itself is array-like, not an
`Array` instance.

## Notes

- For text files specifically, `QTextStream` handles decoding for you
  (`readLine` / `readAll` return strings) — reach for it instead of `readAll()`
  + `.toString()` when reading text.
- See also: `examples/hash-file.js`, `examples/atomic-write.js`.

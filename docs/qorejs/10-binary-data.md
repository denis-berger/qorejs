# Binary data

`QByteArray` (Qt's byte container) and JS `ArrayBuffer` are bridged
automatically by V4:

- **Reading:** a `Q_INVOKABLE` that returns `QByteArray` yields a JS
  `ArrayBuffer`. `ArrayBuffer.prototype.toString()` is overridden to return the
  bytes as a **UTF-8** string.
- **Writing:** a `Q_INVOKABLE` taking `QByteArray` accepts a JS `ArrayBuffer`
  (auto-converted back).

```js
const hash = QCryptographicHash.hash(file.readAll(), QCryptographicHash.Sha256)
// hash is an ArrayBuffer; .toString() gives its UTF-8 view (raw bytes here)
print(Bytes.toHex(hash))        // hex string for display
```

This is V4's built-in `QByteArray` marshalling — qorejs relies on it rather than
re-implementing it.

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
real JS arrays — `Array.isArray()` returns `false`. Use `.length` and index
access; don't call `Array.prototype` methods like `.map` / `.join` / `.filter`
on them. Copy first if you need to:

```js
const files = Fs.walk("/etc")
const js = Array.prototype.slice.call(files)   // now a real array
print(js.filter(function (f) { return f.endsWith(".conf") }).join("\n"))
```

## Notes

- For text files specifically, `QTextStream` handles decoding for you
  (`readLine` / `readAll` return strings) — reach for it instead of `readAll()`
  + `.toString()` when reading text.
- See also: `examples/hash-file.js`, `examples/atomic-write.js`.

# dosjs

A standalone `#!/usr/bin/env dosjs` interpreter built on Qt6 `QQmlEngine`.

Runs both `.js` and `.qml` scripts. Intended as a Python replacement for
system scripting on embedded Linux (Buildroot/dOs targets).

See [CLAUDE.md](CLAUDE.md) for the full design.

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/dosjs examples/hello.js
./build/dosjs examples/hello.qml
```

## License

MIT.

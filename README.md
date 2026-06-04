# qorejs

A standalone `#!/usr/bin/env qorejs` interpreter built on Qt6 `QQmlEngine`.

Runs both `.js` and `.qml` scripts. Intended as a Python replacement for
system scripting on embedded Linux (Buildroot targets).

See [CLAUDE.md](CLAUDE.md) for the full design.

## Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/qorejs examples/hello.js
./build/qorejs examples/hello.qml
```

## License

MIT.

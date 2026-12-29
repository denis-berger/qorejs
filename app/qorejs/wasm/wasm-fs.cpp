#include "wasm-fs.h"

#include <emscripten.h>

void WasmFs::persist()
{
    // One sync at a time: a call while one runs makes it run once more.
    EM_ASM({
        var fs = Module.FS;
        if (!fs) return;
        var st = Module.__wasmFsSync || (Module.__wasmFsSync = { busy: false, again: false });
        if (st.busy) { st.again = true; return; }
        function run() {
            st.busy = true;
            st.again = false;
            fs.syncfs(false, function (err) {
                if (err) console.warn("WasmFs: IDBFS sync failed:", err);
                if (st.again) run();
                else st.busy = false;
            });
        }
        run();
    });
}

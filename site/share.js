// Documents outside of the page: in a link, and in the storage of the browser. Both are
// text that may have been damaged, shortened or written by anybody, so what comes back is
// checked. A document is a Map, file name -> text; its first file is what runs. `shared` is
// the name of the file that both browsers of an example have in common, or "".
//
//   packLink(files, shared)   a Promise of the text that goes behind "#doc="
//   unpackLink(text)       a Promise of { files, shared }, rejected with a message for the
//                          visitor
//   save(key, files, base) keeps files; load(key, base) gives them back, or null. `base`
//                          is what they were made from: other changes are not these
//   forget(key)
const { packLink, unpackLink, save, load, forget } = (function () {
    "use strict";

    const TOO_LARGE = 1 << 20;          // bytes. A small link can hold a very large text
    const PREFIX = "wui-demo:";

    function checked(list) {
        if (!Array.isArray(list) || !list.length || list.length > 20) throw new Error("no list of files");
        list.forEach((file) => {
            if (!Array.isArray(file) || typeof file[1] !== "string" ||
                !/^[A-Za-z0-9][\w-]*(\.[\w-]+)*$/.test(file[0])) throw new Error("not a file");
        });
        if (!list[0][0].endsWith(".qml")) throw new Error("no document");
        return new Map(list);
    }

    async function pipe(bytes, transform) {
        const reader = new Blob([bytes]).stream().pipeThrough(transform).getReader();
        const parts = [];
        let size = 0;
        for (;;) {
            const { done, value } = await reader.read();
            if (done) return new Uint8Array(await new Blob(parts).arrayBuffer());
            parts.push(value);
            size += value.length;
            if (size > TOO_LARGE) {
                reader.cancel();
                throw new Error("too large");
            }
        }
    }

    async function packLink(files, shared) {
        const bytes = await pipe(new TextEncoder().encode(JSON.stringify({ files: [...files], shared })),
                                 new CompressionStream("deflate-raw"));
        let text = "";
        bytes.forEach((b) => { text += String.fromCharCode(b); });
        return btoa(text).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
    }

    async function unpackLink(text) {
        try {
            const packed = atob(text.replace(/-/g, "+").replace(/_/g, "/"));
            const bytes = await pipe(Uint8Array.from(packed, (c) => c.charCodeAt(0)),
                                     new DecompressionStream("deflate-raw"));
            const made = JSON.parse(new TextDecoder("utf-8", { fatal: true }).decode(bytes));
            const files = checked(made.files), shared = made.shared;
            if (shared !== "" && !(files.has(shared) && shared.endsWith(".qml"))) throw new Error("no such file");
            return { files, shared };
        } catch (e) {
            throw new Error("This link is damaged, perhaps it was cut off on its way.");
        }
    }

    // A browser may refuse to store anything: then a change lasts as long as the page.
    function save(key, files, base) {
        try { localStorage.setItem(PREFIX + key, JSON.stringify({ base, files: [...files] })); } catch (e) {}
    }
    function load(key, base) {
        try {
            const kept = JSON.parse(localStorage.getItem(PREFIX + key));
            return kept && kept.base === base ? checked(kept.files) : null;
        } catch (e) { return null; }
    }
    function forget(key) {
        try { localStorage.removeItem(PREFIX + key); } catch (e) {}
    }
    return { packLink, unpackLink, save, load, forget };
})();

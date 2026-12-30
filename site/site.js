// The page around the examples (plans/034-wui-github-pages.md): it starts the engine once,
// hands it the files of a document and connects the engine with the panes that show it: one,
// or several for a document with a shared state, where each stands for a browser of its own.
//
//   #todo         an example
//   #doc=...      a document somebody made here (share.js)
//
// An example as it is runs by itself. A changed one, and one from a link, waits for Run:
// an endless loop in it would block the page again with every reload, and what a stranger
// wrote is the visitor's decision.
//
// <html data-state> is "loading", "running", "waiting" or "error" (site.css, the tests).
(function () {
    "use strict";

    const MADE_UP = " The numbers here are made up, since a browser has no /proc.";
    // The browsers an example is shown in: whose it is, who has logged in, and where it is.
    const ONE = [{ name: "", user: "", address: "device.local/" }];
    const ADA_AND_BEN = ["ada", "ben"].map((name) => ({ name, user: name, address: "app.example/" }));
    // In `folder` below examples/wui/, with their stylesheet in its web/. The first file runs.
    // `shared` is the document that --shared-state names. Those with `tui` need an engine that
    // has it. `terminal` is the command that shows the same without a page.
    const EXAMPLES = [
        { name: "hello", title: "Hello",
          about: "Clicks and input change properties of the document, and what depends on them follows.",
          files: ["hello.qml", "hello.css"] },
        { name: "todo", title: "TodoMVC",
          about: "A list whose rows keep their state, editing in place, and a filter that is part of the address.",
          files: ["todo.qml", "todo.css"] },
        { name: "poll", title: "Poll", folder: "poll/", shared: "poll.qml", browsers: ADA_AND_BEN,
          about: "Two people, ada and ben, each in a browser of their own. Vote in both: the votes are in one document, poll.qml, " +
                 "and app.qml runs once for each browser.",
          files: ["app.qml", "poll.qml", "poll.css"] },
        { name: "tickets", title: "Tickets", folder: "tickets/", shared: "tickets.qml", browsers: ADA_AND_BEN,
          before: "QOREJS_REMOTE_TOKENS=ada:a,ben:b ",
          about: "A web application for several people, again in the browsers of ada and ben: what one of them changes, the other sees at once. " +
                 "The tickets are in an array here. A server has them in an SQLite database, and tickets.qml is the only file that differs.",
          files: ["app.qml", "TicketList.qml", "TicketView.qml", "TicketForm.qml", "tickets.qml", "tickets.css"] },
        { name: "thermostat", title: "Thermostat", folder: "thermostat/", shared: "thermostat.qml", tui: true,
          browsers: [{ name: "wall panel", user: "", address: "device.local/panel" }, { name: "phone", user: "", address: "device.local/" },
                     { name: "in the cellar", user: "", address: "device.local/terminal" }],
          about: "A device with three faces: a panel on the wall, a page for a phone and a terminal in the cellar. All show the same thermostat, so what one of them changes, the others show. " +
                 "The terminal is Cellar.qml, made with Tui. The room is made up.",
          files: ["app.qml", "thermostat.qml", "Cellar.qml", "thermostat.css"] },
        { name: "settings", title: "Settings", folder: "settings/", shared: "settings.qml",
          about: "A form for the settings of a device. The page keeps only what was changed in it, and the device checks all of it before it saves. " +
                 "Switch DHCP off and try the gateway 10.0.0.1.",
          files: ["app.qml", "Field.qml", "settings.qml", "settings.css"] },
        { name: "hooks", title: "Client hooks",
          about: "Browser code for what a document cannot say: a canvas, a log that follows new lines, the clipboard." + MADE_UP,
          files: ["hooks.qml", "hooks.js", "hooks.css"] },
        { name: "dashboard", title: "Dashboard",
          about: "A device dashboard with several pages, a dialog, SVG gauges and an alarm." + MADE_UP,
          files: ["dashboard.qml", "dashboard.js", "dashboard.css"] },
        { name: "cli-admin", title: "Admin page", browsers: [{ name: "", user: "", address: "device.local/#/config/user" }],
          about: "An admin page nobody has drawn: admin-tree.js says what there is to see and to set, and the CliWeb module makes the pages, tables and forms. " +
                 "The same tree is a command line in the next example. The users are in memory here, in an SQLite file on a device." + MADE_UP,
          files: ["cli-admin.qml", "admin-tree.js", "AdminDevice.qml", "cli-admin.css"] },
        { name: "cli", title: "Command line", folder: "cli/", tui: true, terminal: "qorejs examples/cli-admin.js",
          about: "The tree of the admin page once more, now as a command line: paths to go to, tables to print, filter and change, and every value is checked. " +
                 "admin-tree.js is the same file. Give it a node of your own and press Run." + MADE_UP,
          files: ["app.qml", "admin-tree.js", "AdminDevice.qml"] },
        { name: "repl", title: "REPL", folder: "repl/", tui: true, terminal: "qorejs -i",
          about: "The prompt of qorejs, to try JavaScript and the classes of Qt line by line. Here it is part of a page and can change it: " +
                 "page.level = 80 moves the bar above it.",
          files: ["app.qml"] },
        { name: "terminal", title: "Terminal", folder: "terminal/", tui: true,
          about: "Terminals in a page. The list of processes is made with Tui, the terminal side of qorejs, and Processes.qml also runs by itself in a real terminal. " +
                 "Use it with the mouse or the arrow keys: Enter on a line shows its command below. The other terminal has lines of a log." + MADE_UP,
          files: ["app.qml", "Processes.qml", "terminal-app.css"] },
        { name: "gallery", title: "TUI gallery", folder: "gallery/", tui: true, terminal: "qorejs examples/tui/tui-gallery.qml",
          about: "What Tui has for terminals: buttons, lists, tables, forms, layouts. Gallery.qml is the example for a real terminal as it is, app.qml only gives it a place. " +
                 "It wants a keyboard or a mouse, and some room. Tab goes round in it; Escape, Escape, Tab leaves it.",
          files: ["app.qml", "Gallery.qml"] },
        { name: "field-log", title: "Field log",
          about: "Where a phone has been, a point every 10 metres, and notes on the way. The document gets the position from the browser and does the rest. " +
                 "The position is made up here, a bicycle ride round a park: this page does not ask for yours.",
          files: ["field-log.qml", "field-log.css"] }
    ].filter((example) => !example.tui || document.documentElement.dataset.tui === "yes");
    const LINK = "#doc=";
    // Everything the page loads is of its own version (fill.cmake), whatever a browser
    // has kept of an earlier one.
    const VERSION = new URL(document.currentScript.src).search;
    const $ = (id) => document.getElementById(id);

    function state(name, text) {
        document.documentElement.dataset.state = name;
        $("status").textContent = name === "loading" || name === "waiting" ? text : "";
        $("error").replaceChildren(...(name === "error" ? withPlaces(text) : []));
    }

    // --- the engine -------------------------------------------------------------------
    // Text goes to and from it on named channels (wasm/wui-in-page-channel.h). These
    // globals have to be there before it starts; it replaces __qoreWuiSend with its own.
    const receivers = new Map();                    // channel -> function (text)
    window.__qoreApp = "wui";
    window.__qoreWuiPending = [];
    window.__qoreWuiSend = (text, channel) => window.__qoreWuiPending.push([text, channel]);
    window.__qoreWuiOnFrame = (text, channel) => {
        const receive = receivers.get(channel);
        if (receive) receive(text);
    };

    let turn = 0;                                   // of show() and run(): the last one counts
    let answered = null;
    receivers.set("control", (text) => {
        const answer = JSON.parse(text);
        if (answer.run === turn) answered(answer.error);
    });
    // Resolves to what is wrong with the document, "" for nothing. An order that a later
    // one has overtaken is never answered. `what`: see wasm-wui.js.
    function order(what) {
        return new Promise((resolve) => {
            answered = resolve;
            window.__qoreWuiSend(JSON.stringify(Object.assign({ run: turn }, what)), "control");
        });
    }

    function script(url) {
        return new Promise((resolve, reject) => {
            const s = document.createElement("script");
            s.src = url;
            s.onload = resolve;
            s.onerror = () => reject(new Error(url + " did not load"));
            document.head.append(s);
        });
    }
    let engine = "starting";                        // "up", or "gone" until a reload
    function broken(why) {
        engine = "gone";
        state("error", "The engine does not run: " + why + ". Reload the page to try again.");
    }
    async function startEngine() {
        await Promise.all([script("qorejs.js" + VERSION), script("qtloader.js" + VERSION)]);
        await qtLoad({
            locateFile: (name) => name + VERSION,
            preRun: [(module) => fakeDevice(module.FS)],
            print: (text) => { console.log(text); output(text); },
            printErr: (text) => { console.warn(text); output(text); },
            qt: { entryFunction: window.qorejs_entry, containerElements: [],
                  onExit: (e) => broken(e.text || "it ended with code " + e.code) }
        });
        if (engine === "starting") engine = "up";
    }

    // --- the panes --------------------------------------------------------------------
    const panes = [];                               // { element, port, channel, open }

    function closePanes() {
        panes.splice(0).forEach((pane) => {
            receivers.delete(pane.channel);
            pane.port.close();
            pane.element.remove();
        });
    }

    // Resolves when the pane listens.
    function openPane(channel, browser, files) {
        const { port1: port, port2: far } = new MessageChannel();
        const element = $("pane").content.firstElementChild.cloneNode(true);
        const [back, forward, address] = [".back", ".forward", ".address"].map((name) => element.querySelector(name));
        const pane = { element, port, channel, open: false };
        panes.push(pane);
        element.querySelector(".name").textContent = browser.name;
        back.onclick = () => port.postMessage({ go: -1 });
        forward.onclick = () => port.postMessage({ go: 1 });
        const traffic = makeTraffic(element.querySelector(".traffic"));
        const frame = document.createElement("iframe");
        frame.title = "The running example" + (browser.name ? ", " + browser.name : "");
        frame.sandbox = "allow-scripts allow-forms";
        frame.allow = "clipboard-write *; geolocation 'none'";        // see ride.js
        frame.src = "pane.html" + VERSION;
        receivers.set(channel, (text) => {
            port.postMessage({ frame: text });
            traffic.down(text);
        });
        return new Promise((resolve) => {
            port.onmessage = ({ data }) => {
                if (data.frame !== undefined) {
                    traffic.up(String(data.frame));
                    window.__qoreWuiSend(data.frame, channel);
                } else if (data.output !== undefined) output(String(data.output));
                else if (data.address !== undefined) {
                    address.textContent = data.address;
                    back.disabled = !data.back;
                    forward.disabled = !data.forward;
                } else if (data.status === "connected") resolve();
                else if (data.status === "open" && engine !== "gone") {
                    pane.open = true;
                    if (panes.every((p) => p.open)) state("running");
                }
            };
            frame.onload = () => {
                frame.onload = null;
                frame.contentWindow.postMessage({ files, address: browser.address }, "*", [far]);
            };
            element.querySelector(".bar").after(frame);
            $("panes").append(element);
        });
    }

    // --- what the document prints, and places in it ------------------------------------
    // "todo.qml:3" in a message is a button that goes there.
    function withPlaces(text) {
        const inMemory = /qrc:\/qore-memory\/\d+\//g;       // where the engine has the files
        return text.replace(inMemory, "").split(/([\w.-]+\.(?:qml|js|css):\d+)/).map((part, i) => {
            const [file, line] = part.split(":");
            if (i % 2 === 0 || !shown || !shown.texts.has(file)) return part;
            const b = document.createElement("button");
            b.type = "button";
            b.textContent = part;
            b.onclick = () => goTo(file, Number(line));
            return b;
        });
    }
    function goTo(file, line) {
        showFile(file);
        const area = $("text"), before = area.value.split("\n").slice(0, line - 1);
        const start = before.reduce((sum, l) => sum + l.length + 1, 0), end = area.value.indexOf("\n", start);
        area.focus();
        area.setSelectionRange(start, end < 0 ? area.value.length : end);
        area.scrollTop = (line - 4) * parseFloat(getComputedStyle(area).lineHeight);
        area.scrollLeft = 0;
    }

    function output(text) {
        const area = $("output"), atEnd = area.scrollHeight - area.scrollTop - area.clientHeight < 8;
        const line = document.createElement("div");
        line.append(...withPlaces(text.length > 2000 ? text.slice(0, 2000) + "…" : text));
        area.append(line);
        if (area.children.length > 200) area.firstChild.remove();
        if (atEnd) area.scrollTop = area.scrollHeight;
    }

    // --- the source --------------------------------------------------------------------
    // The document on the page: { key, base, about, where, command, waits, original, example, texts,
    // file }. original and texts are Maps, file name -> text, as it came and as it is now.
    // `example` is what it is or was made from. For key and base see share.js; `waits` is why
    // it does not run by itself, or "".
    let shown = null;

    const changed = () => [...shown.texts].some(([file, text]) => text !== shown.original.get(file));

    // The colours behind the source. A very long one has none: every key would wait for them.
    function paint() {
        const text = $("text").value, colors = document.createDocumentFragment();
        for (const [kind, piece] of text.length > 100000 ? [] : highlight(text, shown.file)) {
            const part = kind ? document.createElement("span") : document.createTextNode(piece);
            if (kind) {
                part.className = kind;
                part.textContent = piece;
            }
            colors.append(part);
        }
        $("colors").replaceChildren(colors);
        follow();
    }
    // Moved and not scrolled: without scrollbars of its own it would end somewhere else.
    function follow() {
        $("colors").style.transform = `translate(${-$("text").scrollLeft}px, ${-$("text").scrollTop}px)`;
    }

    function showFile(file) {
        if (shown.file !== file) {
            shown.file = file;
            $("text").value = shown.texts.get(file);
            $("text").scrollTop = $("text").scrollLeft = 0;
            $("text").setAttribute("aria-label", "Source of " + file);
            paint();
        }
        $("files").replaceChildren(...[...shown.texts.keys()].map((name) => {
            const b = document.createElement("button");
            b.type = "button";
            b.textContent = name;
            b.setAttribute("role", "tab");
            b.setAttribute("aria-selected", String(name === file));
            b.onclick = () => showFile(name);
            return b;
        }));
        $("reset").hidden = !changed();
    }

    function edited() {
        shown.texts.set(shown.file, $("text").value);
        paint();
        $("reset").hidden = !changed();
        // Kept at once: a document that never ends takes the page with it.
        if (changed()) save(shown.key, shown.texts, shown.base);
        else forget(shown.key);
    }

    const loaded = new Map();                       // file below ex/ -> Promise of its text
    function textOf(file) {
        if (!loaded.has(file))
            loaded.set(file, fetch("ex/" + file + VERSION).then((r) => {
                if (!r.ok) throw new Error(file + " did not load (" + r.status + ")");
                return r.text();
            }).catch((e) => {
                loaded.delete(file);
                throw e;
            }));
        return loaded.get(file);
    }

    async function documentOf(hash) {
        if (hash.startsWith(LINK)) {
            const base = hash.slice(LINK.length), { files, example: name } = await unpackLink(base);
            const example = EXAMPLES.find((e) => e.name === name);
            if (!example || (example.shared && !files.has(example.shared)))
                throw new Error("This link was made with another version of this page.");
            return { key: "link", base, original: files, example, where: "", command: "",
                     about: "A document from a link. Anybody can make one, so look at the source first if you do not know where the link comes from.",
                     waits: "This document came with the link. Press Run to start it." };
        }
        const example = EXAMPLES.find((e) => "#" + e.name === hash) || EXAMPLES[0];
        const { folder = "", shared = "", before = "", terminal = "" } = example, at = "examples/wui/" + folder;
        const texts = await Promise.all(example.files.map((file) => textOf(folder + file)));
        return { key: example.name, base: "", about: example.about, waits: "", example,
                 where: terminal ? "In a terminal" : "With a server",
                 command: terminal || before + "qorejs --serve-web " + at + example.files[0] + " --web-root " + at + "web" +
                          (shared ? " --shared-state " + at + shared : ""),
                 original: new Map(example.files.map((file, i) => [file, texts[i]])) };
    }

    async function show() {
        const mine = ++turn;
        closePanes();
        order({ panes: [] });                       // whatever runs has to end
        $("output").replaceChildren();
        if (engine !== "gone") state("loading", "");
        const fromLink = location.hash.startsWith(LINK);
        const current = EXAMPLES.find((e) => "#" + e.name === location.hash) || EXAMPLES[0];
        for (const link of $("examples").children)
            link.setAttribute("aria-current", String(!fromLink && link.hash === "#" + current.name));
        let doc, error = "";
        try { doc = await documentOf(location.hash); } catch (e) { error = e.message; }
        if (mine !== turn) return;
        shown = doc || null;
        document.documentElement.toggleAttribute("data-empty", !shown);
        $("about").textContent = shown ? shown.about : "";
        $("where").textContent = shown ? shown.where : "";
        $("command").textContent = shown ? shown.command : "";
        $("real").hidden = !shown || !shown.command;
        if (!shown) return state("error", error);
        shown.texts = load(shown.key, shown.base) || new Map(shown.original);
        showFile([...shown.texts.keys()][0]);
        if (engine === "gone") return;
        if (changed()) state("waiting", "Your changes from last time are still here. Press Run to start them, or Reset for the original.");
        else if (shown.waits) state("waiting", shown.waits);
        else run();
    }

    async function run() {
        if (!shown || engine === "gone") return;
        const mine = ++turn, files = Object.fromEntries(shown.texts), app = [...shown.texts.keys()][0];
        const { shared = "", browsers = ONE } = shown.example;
        const views = browsers.map((browser, i) => ({ name: "pane" + mine + "-" + i, user: browser.user }));
        closePanes();
        $("output").replaceChildren();
        state("loading", engine === "up" ? "" : "Loading the engine…");
        await Promise.all(views.map(({ name }, i) => openPane(name, browsers[i], files)));
        if (mine !== turn) return;
        const error = await order({ files, app, shared, panes: views });
        if (!error) return;
        closePanes();
        state("error", error);
    }

    // --- start --------------------------------------------------------------------------
    let note = null;
    function copied(text) {
        clearTimeout(note);
        $("copy").textContent = text;
        note = setTimeout(() => { $("copy").textContent = "Copy link"; }, 3000);
    }
    async function copyLink() {
        const url = new URL(location.href);
        url.hash = changed() || shown.waits ? LINK + await packLink(shown.texts, shown.example.name) : shown.key;
        try {
            await navigator.clipboard.writeText(url.href);
            copied("Copied");
        } catch (e) {
            history.replaceState(null, "", url);
            copied("It is in the address bar");
        }
    }

    $("examples").append(...EXAMPLES.map((example) => {
        const link = document.createElement("a");
        link.href = "#" + example.name;
        link.textContent = example.title;
        return link;
    }));
    $("text").oninput = edited;
    $("text").onscroll = follow;
    $("text").onkeydown = (e) => {
        if (e.key !== "Enter" || !(e.ctrlKey || e.metaKey)) return;
        e.preventDefault();
        run();
    };
    $("run").onclick = () => {
        run();
        $("result").scrollIntoView({ block: "nearest" });       // it is above on a phone
    };
    $("reset").onclick = () => {
        forget(shown.key);
        show();
    };
    $("copy").onclick = copyLink;
    addEventListener("hashchange", show);

    show();
    startEngine().catch((e) => broken(e.message));
})();

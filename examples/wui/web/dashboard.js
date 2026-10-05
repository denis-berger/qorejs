// Client hooks for examples/wui/dashboard.qml — loaded because the page lists
// it in Page.scripts. Each Wui.hook() is a template: every node with that
// `hook` name gets its own instance (Object.create), with `this.el` (the DOM
// node) and `this.emit(signal, data)`.
//
//   mounted()             the node is in the DOM, with its children
//   updated()             its props or children changed (batched per frame)
//   destroyed()           it left the DOM
//   received(name, data)  the document called element.push(name, data)

// A <canvas> line chart. The data is state (data-points), so any viewer — or
// the same one after a reconnect — draws the same thing; a click goes back as
// the document's `picked` signal. (Copied verbatim from web/hooks.js.)
Wui.hook("chart", {
    mounted: function () {
        var self = this;
        this.el.addEventListener("click", function (e) {
            var pts = self.points();
            if (!pts.length) return;
            var r = self.el.getBoundingClientRect();
            var x = (e.clientX - r.left) / r.width;
            var i = Math.max(0, Math.min(pts.length - 1, Math.round(x * (pts.length - 1))));
            self.emit("picked", { index: i, value: pts[i] });
        });
        this.draw();
    },
    updated: function () { this.draw(); },
    points: function () {
        try { return JSON.parse(this.el.getAttribute("data-points") || "[]"); }
        catch (e) { return []; }
    },
    draw: function () {
        var c = this.el, g = c.getContext("2d"), pts = this.points();
        var w = c.width, h = c.height, pad = 8;
        var css = getComputedStyle(c);
        g.clearRect(0, 0, w, h);
        if (pts.length < 2) return;
        var top = Math.max(1, Math.pow(2, Math.ceil(Math.log2(Math.max.apply(null, pts) || 1))));
        var x = function (i) { return pad + i * (w - 2 * pad) / (pts.length - 1); };
        var y = function (v) { return h - pad - v / top * (h - 2 * pad); };
        g.lineWidth = 2;
        g.strokeStyle = css.getPropertyValue("--accent") || "#2f6fde";
        g.beginPath();
        pts.forEach(function (v, i) { if (i) g.lineTo(x(i), y(v)); else g.moveTo(x(i), y(v)); });
        g.stroke();
        g.fillStyle = css.getPropertyValue("--muted") || "#667";
        g.font = "11px system-ui, sans-serif";
        g.fillText(String(top), pad, pad + 10);
        var mark = Number(c.getAttribute("data-mark"));
        if (mark >= 0 && mark < pts.length) {
            g.fillStyle = g.strokeStyle;
            g.beginPath();
            g.arc(x(mark), y(pts[mark]), 4, 0, 2 * Math.PI);
            g.fill();
        }
    }
});

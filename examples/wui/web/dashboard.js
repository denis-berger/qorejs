// The hooks of examples/wui/dashboard.qml (Page.scripts). Each node with that `hook` gets an
// instance of its own, with `this.el` and `this.emit(signal, data)`:
//
//   mounted()             the node is in the page, with its children
//   updated()             its properties or children have changed
//   destroyed()           it is gone
//   received(name, data)  the document called element.push(name, data)

// Marks the current tab. With Router.perViewer the server cannot: the location is not part of the
// document. The same for "not found".
Wui.hook("nav", {
    mounted: function () {
        var self = this;
        this.mark = function () {
            var links = self.el.querySelectorAll("a[href]");
            var known = false;
            for (var i = 0; i < links.length; i++) {
                var h = links[i].getAttribute("href");
                var on = h === location.pathname;
                links[i].classList[on ? "add" : "remove"]("on");
                known = known || on;
            }
            known = known || /^\/proc\/\d+$/.test(location.pathname);
            var nf = document.querySelector('[data-k="notfound"]');
            if (nf) {
                nf.style.display = known ? "none" : "";
                if (!known)
                    nf.querySelector("h2").textContent = "Nothing at " + location.pathname;
            }
        };
        // After the click the link moves the page: mark on the next turn. Back and reload are popstate.
        this.el.addEventListener("click", function () { setTimeout(self.mark, 0); });
        window.addEventListener("popstate", this.mark);
        this.mark();
    },
    destroyed: function () { window.removeEventListener("popstate", this.mark); }
});

// A line chart, the same as in web/hooks.js. The samples are state, so any browser draws the
// same; a click is the signal `picked`.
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
        // Full scale: the next power of two. Below 1 that would leave the line at the bottom:
        // a quarter more than the maximum.
        var m = Math.max.apply(null, pts) || 0;
        var top = m >= 1 ? Math.pow(2, Math.ceil(Math.log2(m)))
                         : (Math.ceil(m * 125) / 100 || 0.01);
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

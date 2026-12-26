#!/usr/bin/env qorejs
// Skins of items that come later, colors as text, drawing at the left edge, a cursor that
// is outside (review findings R10-20, R10-21).
var t = require("./tui-cases.js"), check = t.check, screen = t.screen;

var SKIN = "skin: Skin { components: ({ Button: own, Label: angle }); property Component own: Component { Button { } } " +
    "property Component angle: Component { Item { contentWidth: host.text.length + 2; contentHeight: 1; " +
    "onPaintRequested: (p) => p.text(0, 0, '<' + host.text + '>') } } } ";

t.run([
function () {
    screen(SKIN + "property alias v: v; property Component c: Component { Vbox { Label { text: 'late' } Button { text: 'own' } } } " +
           "Vbox { id: v; Label { text: 'l' } Button { text: 'b'; focus: true } }");
}, function (s) {
    check("a skin that leaves a widget its own look", t.rows(), ["<l>", "[ b ]"]);
    s.v.adopt(s.c.createObject(null));
}, function (s) {
    check("items that come later", t.rows(), ["<l>", "[ b ]", "<late>", "[ own ]"]);

// ---- colors
    screen("theme: Theme { accent: ({ fg: '#ff0000', bg: '#0f0' }); muted: ({ fg: 'red', attrs: Attr.Dim }); " +
           "header: ({ fg: null, bg: undefined }) }");
}, function (s) {
    check("as text", s.resolveRole("accent"), { attrs: 0, bg: 0x00ff00, fg: 0xff0000 });
    check("no color", s.resolveRole("muted"), { attrs: 2, bg: -1, fg: -1 });
    check("null is not black", s.resolveRole("header"), { attrs: 0, bg: -1, fg: -1 });
    check("a missing one neither", s.resolveMuted({ attrs: 0 }).fg, -1);

// ---- drawing
    screen("Hbox { Label { text: 'LEFT' } Item { contentWidth: 4; contentHeight: 1; onPaintRequested: (p) => p.text(-3, 0, 'abcdefghij') } " +
           "Item { contentWidth: 3; contentHeight: 1; onPaintRequested: (p) => p.text(-1, 0, '\u6f22x') } Label { text: 'RIGHT' } }");
}, function () {
    check("left of the item", t.rows(), ["LEFTdefg x RIGHT"]);
    screen("Item { focus: true; contentWidth: 5; contentHeight: 1; property int c: 2; cursorScreenCol: c; cursorScreenRow: 0; cursorShape: 5 }");
}, function (s) {
    check("a cursor", s.ttyCapturedOutput().indexOf("\x1b[1;3H") > 0, true);
    s.children[0].c = -1;
}, function (s) {
    check("outside", /\x1b\[\?25l[^h]*$/.test(s.ttyCapturedOutput()), true);
    s.children[0].c = 200;
}, function (s) {
    check("on the other side", /\x1b\[\?25l[^h]*$/.test(s.ttyCapturedOutput()), true);
}]);

#pragma once

#include <QString>

// HTML text for the server-side first paint. Every piece of markup is BUILT here from parts, never
// copied through from a value of the document.
namespace wuihtml {

// Text content and double-quoted attribute values: & < > " escaped.
QString escape(const QString& text);

// A tag or attribute name safe to emit verbatim (letters, digits, - _ : .,
// starting with a letter). Anything else is not emitted at all.
bool validName(const QString& name);

// Elements with no end tag (<input>, <img>, …) — no content, no children.
bool isVoid(const QString& tag);

// Elements whose content the HTML parser does not read as markup (<script>, <style>): escaped it
// would mean something else, so the browser has to build them.
bool isRawText(const QString& tag);

// The allow-list of the `html` property, as markup; the same as sanitize() in lib/web/wui.js: inline
// tags only, class/title/lang/dir, `a href` limited to http(s)/mailto/tel/relative; script/style/…
// dropped with their content, other unknown tags with their text kept. The output is made anew from
// the tokens: nothing in the input gets through as markup that the allow-list did not rebuild.
// Takes time in proportion to the length, whatever the input.
QString sanitizeInline(const QString& html);

// camelCase CSS property (the DOM style key, el.style[k]) -> its CSS name.
// A name that already has a dash is kept; `cssFloat` is `float`.
QString cssName(const QString& key);

} // namespace wuihtml

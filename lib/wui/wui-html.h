#pragma once

#include <QString>

// HTML text helpers for the server-side first paint (plans/020-wui.md §9.13b).
// Every piece of markup the server emits is BUILT here from parts, never copied
// through from a document value — the same by-construction safety the browser
// patcher has (it builds with createElement, never innerHTML).
namespace wuihtml {

// Text content and double-quoted attribute values: & < > " escaped.
QString escape(const QString& text);

// A tag or attribute name safe to emit verbatim (letters, digits, - _ : .,
// starting with a letter). Anything else is not emitted at all.
bool validName(const QString& name);

// Elements with no end tag (<input>, <img>, …) — no content, no children.
bool isVoid(const QString& tag);

// Elements the HTML parser does not read as markup (<script>, <style>,
// <textarea>'s RCDATA aside): their content cannot be emitted escaped and mean
// the same thing, so the server leaves them to the browser to build.
bool isRawText(const QString& tag);

// The `html` property's allow-list (§9.2), as markup: the patcher's tokenizer
// (lib/web/wui.js sanitize()) ported — inline tags only, class/title/lang/dir,
// `a href` limited to http(s)/mailto/tel/relative; script/style/… dropped with
// their content, other unknown tags dropped with their text kept. The output
// is re-serialized from the tokens (text decoded, then escaped), so nothing in
// the input reaches the browser as markup unless the allow-list rebuilt it.
// Takes time in proportion to the length, whatever the input.
QString sanitizeInline(const QString& html);

// camelCase CSS property (the DOM style key, el.style[k]) -> its CSS name.
// A name that already has a dash is kept; `cssFloat` is `float`.
QString cssName(const QString& key);

} // namespace wuihtml

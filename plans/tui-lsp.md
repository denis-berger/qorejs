# Syntax Highlighting / LSP — Future Plan

## Context

Exploration of feasibility for adding syntax highlighting and language-server
support to the TUI live editor. Decision: **defer to a separate future plan**.

## Feasibility Summary

- **Rendering**: Already supported. Each `Cell` has per-cell `fg`/`bg`/`attrs`.
  No framework changes needed.
- **Syntax highlighting** (easiest path): Regex-based JS tokenizer in the
  EditorPane, producing style ranges fed to a `highlights` property on
  TextEdit. ~1 day effort.
- **LSP**: Significant effort (JSON-RPC transport, message parsing, UI
  integration). Only worthwhile if `qmlls` is available on target.

No action items for the current live editor plan (`plans/done/tui-live-editor.md`).

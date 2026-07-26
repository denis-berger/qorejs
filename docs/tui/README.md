# TUI Documentation

`Tui` is a terminal-UI toolkit shipped as a host-agnostic QML module. Start with
the [Overview](01-overview.md), then dive into a topic.

### Getting started
- **[Overview](01-overview.md)** — what `Tui` is, the three hosts, your first
  screen, how to run it.
- **[Layout](02-layout.md)** — flexbox containers (`Vbox`/`Hbox`/`Grid`/`Stack`)
  and the `Tui.*` sizing properties.
- **[Widgets](03-widgets.md)** — reference for `Label`, `Button`, `Checkbox`,
  `RadioButton`/`RadioSet`, `Input`, `TextEdit`, `List`, `SelectionList`,
  `Tree`, `Table`, `Progress`, `Spinner`, `Repeater`, plus
  [styled text](03-widgets.md#styled-text).

### Interaction
- **[Focus & keyboard](04-focus-and-keyboard.md)** — focus model, Tab/arrow
  traversal, key handlers.
- **[Mouse](05-mouse.md)** — `mouseMode` policy, per-item participation, events.
- **[Text input](06-text-input.md)** — `Input`/`TextEdit` and the hardware cursor.

### Structure
- **[Scrolling & clipping](07-scrolling-and-clipping.md)** — `ScrollView`,
  `Canvas`, viewports.
- **[Overlays & dialogs](08-overlays.md)** — `Popup`: modal dialogs, menus, toasts.
- **[Inline mode](09-inline-mode.md)** — `InlineRegion` for non-fullscreen TUIs.

### Authoring & styling
- **[Custom widgets](10-custom-widgets.md)** — build a widget in QML with `Item` +
  the painter.
- **[Theming](11-theming.md)** — color roles + glyph presets.
- **[Skins](12-skins.md)** — swap how widgets draw.

### Operations
- **[Running & testing](13-running-and-testing.md)** — headless runs, terminal
  restore, the `console.log` gotcha, and the `inspect()`/`Render` test hooks.
- **[Remote UI](14-remote.md)** — `--serve` / `--remote-ui`: run a `Screen` on
  one machine, render and drive it from another.
- **[Device state](15-device-state.md)** — `--serve-state` / `--remote-state`:
  stream device *state* instead of the screen and render locally.

Runnable examples live in [`examples/tui/`](../../examples/tui/); design notes in
[`plans/`](../../plans/).

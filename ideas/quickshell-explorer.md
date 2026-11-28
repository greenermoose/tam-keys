# Quickshell Keybinding Explorer (`tamlinux/src/desktop/shell/services/keybindings`)

## What it is

The Tamlinux 0.4.x–0.7.x Keybinding Explorer and Text Macro Manager,
implemented in QML and JavaScript (`Explorer.qml`, `KeybindingsModel.js`,
`BindingCatalog.js`, `Service.qml`) inside Quickshell (`v0.4.7`).

## Ideas worth taking

- **Pure model separated from UI (`KeybindingsModel.js`):** adopt (PH01,
  `0.1.0`). Ported directly to `src/model.c`, `src/catalog.c`, and
  `src/macros.c` so every parsing, sorting, filtering, availability, and
  macro rule is unit-tested in C17 without starting a window.
- **Exact chord + command catalog matching (`BindingCatalog.js`):** adopt
  (PH01, `0.1.0`). Explanations, rationales, and mnemonics attach only when
  `mask`, `key`, `dispatcher`, and `arg` all match, preventing stale
  product explanations on user overrides.
- **Opt-in Wayland shortcut inhibition ("Try a shortcut"):** adopt (PH01,
  `0.1.0`). Uses `zwp_keyboard_shortcuts_inhibit_manager_v1` only while
  Capture Mode is active and the window is focused.
- **5-column `Meta` availability matrix:** adopt (PH01, `0.1.0`). Gives an
  at-a-glance map of bound and free `Meta`, `Meta+Alt`, `Meta+Ctrl`, and
  `Meta+Shift` slots across the keyboard.
- **Integrated `Meta + Alt` Text Macro manager backed by `tam-macro
  replace`:** adopt (PH01, `0.1.0`). Keeps macro inspection, key recording,
  conflict checks, and atomic updates in the same window.
- **Layered `Escape` peeling:** adopt (PH01, `0.1.0`). Peels one active
  sub-mode or filter at a time before closing the window.

## Things to avoid

- **Requiring a running Quickshell daemon and IPC round-trip to open the
  explorer:** reject. `tam-keys` runs as a standalone C17 + EFL binary that
  connects directly to `$TAM_PANE_SOCKET` and starts in milliseconds even
  if the desktop shell is restarted or absent.
- **Spawning `sh -c "command -v ..."` on every row selection:** reject.
  `tam-keys` resolves executables directly in C using `libtam`'s
  `tam_which()`.

## Where to look

- `tamlinux/src/desktop/shell/services/keybindings/KeybindingsModel.js`
- `tamlinux/src/desktop/shell/services/keybindings/Explorer.qml`
- `tamlinux/src/desktop/shell/services/keybindings/BindingCatalog.js`

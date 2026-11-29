# P03: Cross-application keymaps and interactive rebinding (0.3.x)

**Status:** not started (planned)

## Goal

Extend `tam-keys` from desktop compositor shortcuts to browse every
Tamlinux application's `keys/keybindings.md` and edit user keybindings in
the shared `libtam` binding format.

## Versions

- **0.3.0** Application keymap browser indexing the standard `Ctrl` and
  `Alt` maps across `tam-pane`, `tam-last`, `tam-clam`, `tam-edit`,
  `tam-file`, `tam-view`, `tam-clif`, and `tam`. `tam-clif` adds
  per-context maps (`[default]`, `[messages]`, `[view]`, `[compose]`),
  so the browser groups an app's bindings by context.
- **0.3.1** Interactive user rebinding editor enforcing the
  three-physical-key ceiling, modifier ownership contract (`Meta` for
  desktop, `Meta+Alt` for macros, `Ctrl`/`Alt` for apps), and collision
  checks. Collision checks also refuse keys the Linux console or
  terminals swallow: `Alt+Left`, `Alt+Right` and `Alt+F1` to `Alt+F12`
  (kernel VT switching), and `Alt+[` and `Alt+]` (they send `ESC [` and
  `ESC ]`, which start CSI and OSC sequences).

## Acceptance

- Users can inspect both compositor (`Meta`) and application (`Ctrl` /
  `Alt`) bindings in one unified explorer.
- User overrides write atomically and preserve existing comments and
  unrelated bindings.

## Dependencies

- Shared `libtam` keybinding parser (`tam_key`). Key names already
  parse with `tam_key_name_parse`; the file format does not exist yet.
- A strict INI reader in libtam (`tam_ini`, planned; tam-clif P1 needs
  it too, based on tam-ring's `src/config.c` rules), with a small
  `binds.ini` reader on top: `[context]` sections, `Key = widget`
  lines, `unbind`, and `Meta+` chords refused.
- Live records from each app instead of parsing Markdown: an app
  prints its effective bindings (defaults plus user overrides), in the
  style of `tam-keys --records`, so the browser shows what is really
  bound. `keys/keybindings.md` stays the human explanation.

## Risks

- Avoiding silent overwrites of hand-written Lua or INI config files;
  mitigate by keeping user overrides in dedicated included files.

## Open points

- Exact file path convention for per-app user keymap overrides.
  Proposed: `$XDG_CONFIG_HOME/tamlinux/<app>/binds.ini`, which tam-clif
  already plans (tam-clif `keys/keybindings.md`).
- The name and output format of the per-app records option (for
  example `--binds`).

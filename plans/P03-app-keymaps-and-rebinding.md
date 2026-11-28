# P03: Cross-application keymaps and interactive rebinding (0.3.x)

**Status:** not started (planned)

## Goal

Extend `tam-keys` from desktop compositor shortcuts to browse every
Tamlinux application's `keys/keybindings.md` and edit user keybindings in
the shared `libtam` binding format.

## Versions

- **0.3.0** Application keymap browser indexing the standard `Ctrl` and
  `Alt` maps across `tam-pane`, `tam-last`, `tam-clam`, `tam-edit`,
  `tam-file`, `tam-view`, and `tam`.
- **0.3.1** Interactive user rebinding editor enforcing the
  three-physical-key ceiling, modifier ownership contract (`Meta` for
  desktop, `Meta+Alt` for macros, `Ctrl`/`Alt` for apps), and collision
  checks.

## Acceptance

- Users can inspect both compositor (`Meta`) and application (`Ctrl` /
  `Alt`) bindings in one unified explorer.
- User overrides write atomically and preserve existing comments and
  unrelated bindings.

## Dependencies

- Shared `libtam` keybinding parser (`tam_key`).

## Risks

- Avoiding silent overwrites of hand-written Lua or INI config files;
  mitigate by keeping user overrides in dedicated included files.

## Open points

- Exact file path convention for per-app user keymap overrides.

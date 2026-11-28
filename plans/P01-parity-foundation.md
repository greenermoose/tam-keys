# P01: Quickshell Explorer parity in EFL (0.1.x)

**Status:** done (`0.1.0` landed on `dev` 2026-11-27)

## Goal

Replicate the full functionality of the Quickshell Keybinding Explorer
(`src/desktop/shell/services/keybindings/`) in a standalone C17 + EFL
(`Elementary`) program (`tam-keys`) that connects directly to `tam-pane`
over its Unix socket (with a Hyprland fallback) and launches on `Meta + K`.

## Decided

Fred decided on 2026-11-27:
- Build `tam-keys` with EFL instead of Quickshell in a new repository
  following the `tam-idol` standard.
- Start by replicating the Quickshell Keybinding Explorer functionality.
- Wire `Meta + K` under `tam-pane` to launch `tam-keys` (including in
  `~/.config/tam-pane/init.lua` for immediate use and in `tamlinux` on
  `dev`).

## Versions

- **0.1.0** Complete `tam-idol 1.5.0` repository and EFL parity build:
  - Pure C17 model (`src/model.c`), curated 244-entry default metadata
    catalog (`src/catalog.c`) + user `$XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json`
    reader, and text macro parser/validator (`src/macros.c`).
  - Native `tam-pane` Unix socket IPC client (`src/backend.c`) using
    `libtam`'s `tam_sock_connect()` and `tam_sock_read_line()`, Hyprland
    fallback via `tam_exec()`, and instant executable path resolution via
    `tam_which()`.
  - Wayland `zwp_keyboard_shortcuts_inhibit_manager_v1` client
    (`src/inhibit.c`) for safe shortcut and macro key capture while
    focused.
  - EFL (`Elementary`) graphical interface (`src/ui.c`) with Tamarack
    Dark/Light colors, Shortcuts & Text Macros tabs (`Ctrl+1` / `Ctrl+2`),
    live search, Modifier/Group/Sort filters, Reset filters, two-pane
    list and detail inspector, 5-column Availability table, "Try a
    shortcut" Capture Mode, and full Text Macros CRUD (`tam-macro replace`
    and `wl-copy`).
  - CLI modes: `--print` (`-p`), `--records`, `--section shortcuts|macros`,
    `--version` (`-v`), and `--help` (`-h`).

## Acceptance

- `../tam-idol/tools/idol-check /home/fred/Code/tamlinux/tam-keys` passes.
- `make`, `make test`, and `make sanitize` pass all unit tests (`test_model`,
  `test_catalog`, `test_macros`, `test_backend`) and the headless
  `tam-pane` integration check (`tests/test_tam_pane_headless.sh`).
- `make install PREFIX=$HOME/.local` installs `~/.local/bin/tam-keys`.
- Pressing `Meta + K` in `tam-pane` launches `tam-keys` centered as a
  floating window (`1040x720`).
- Selecting or capturing a shortcut never executes its action.

## Dependencies

- `libtam` (linked statically from `LIBTAM_PREFIX`).
- `efl` (`elementary`, `ecore-wl2`, `evas`, `ecore`, `eina`),
  `wayland-client`, `wayland-protocols`, and `xkbcommon`.

## Risks

- **EFL Wayland surface integration for shortcut inhibition:** Mitigated by
  extracting `Ecore_Wl2_Window` via `elm_win_wl_window_get()`, obtaining its
  `wl_surface` and `wl_display`, and binding
  `zwp_keyboard_shortcuts_inhibit_manager_v1` directly on the client
  Wayland connection.

## Open points

- None for PH01.

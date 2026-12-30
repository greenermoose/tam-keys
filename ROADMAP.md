# tam-keys roadmap

`tam-keys` is Tamlinux's graphical Keybinding Explorer and Text Macro
Manager, written in C17 with `libtam`, a default tam-atom (Ta) interface,
and an opt-in EFL (Elementary) interface.

- **Current version:** `0.3.10` (branch `dev`)
- **Progress:** 2 of 4 phases done (PH01 parity foundation complete; PH02 default Ta landed, keyboard diagram planned; PH03 done 2026-12-25 after Fred's trials; PH04 planned).
- **Versioning:** Semantic versioning; during `0.x`, minor marks a phase and
  patch marks milestones or fixes within it.

## Phase summary

| Phase | Versions | Goal | Plan | Status |
| --- | --- | --- | --- | --- |
| **PH01** | 0.1.x | Replicate the Quickshell Keybinding Explorer in C17 + EFL with `tam-pane` IPC, shortcut capture, and text macro management | [P01-parity-foundation.md](plans/P01-parity-foundation.md) | Done (2026-11-27) |
| **PH02** | 0.2.x | Add physical keyboard layout visualizer (`fred.keyboard` board view) and `tam-pane` one-handed chord composer preview | [P02-keyboard-board-and-chord-integration.md](plans/P02-keyboard-board-and-chord-integration.md) | In progress |
| **PH03** | 0.3.x | Browse per-application Tamlinux keymaps (`keys/keybindings.md`) and edit user bindings in the shared `libtam` format | [P03-app-keymaps-and-rebinding.md](plans/P03-app-keymaps-and-rebinding.md) | Done (2026-12-25) |
| **PH04** | 1.0.0 | Retire the Quickshell Keybinding Explorer service and make `tam-keys` Tamlinux's sole shortcut explorer (only on Fred's word) | [P04-retire-quickshell-explorer.md](plans/P04-retire-quickshell-explorer.md) | Quickshell is retired; 1.0.0 waits for PH02 and Fred |

## Decided

Fred decided these on 2026-11-27:

- Use EFL (Enlightenment Foundation Libraries / Elementary) instead of
  Quickshell to build `tam-keys` in its own repository following the
  `tam-idol` standard.
- Start by replicating the full functionality of the Quickshell Keybinding
  Explorer (live shortcut browsing, search, modifier/group filters, sort
  order, curated + custom metadata catalog, availability table, Wayland
  shortcut-inhibited "Try a shortcut" capture mode, and `Meta + Alt` text
  macro management).
- Launch `tam-keys` on `Meta + K` when running `tam-pane`.

## Phases and milestones

### Phase PH01: Quickshell Explorer parity in EFL (0.1.x) — [P01-parity-foundation.md](plans/P01-parity-foundation.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.1.0** | `tam-idol 1.5.0` repository, pure C17 model/catalog/macro engine, native `tam-pane` socket IPC + Hyprland fallback, EFL two-pane Shortcuts & Text Macros UI, Wayland shortcut inhibitor capture mode, unit/headless test suite, and `Meta + K` launch in `tam-pane` | Done (2026-11-27) |
| **0.1.1** | Fix `Esc` closing across all focus states (`elm_object_event_callback_add` + `elm_entry` `aborted`), fix stacked view layout, card/window padding, left-aligned labels, scrollers, and native Wayland fractional-scale HiDPI rendering (`wp_fractional_scale_v1` + `wp_viewporter`) | Done (2026-11-27) |
| **0.1.2** | Default to Wayland SHM (`ELM_ACCEL=none`) and `ELM_DISPLAY=wl` when `WAYLAND_DISPLAY` is set to eliminate unnecessary EGL/DRM and X11 probes | Done (2026-11-27) |
| **0.1.3** | Default `EVAS_WAYLAND_SHM_DISABLE_DMABUF=1` so `ecore_wl2` skips the legacy `libdrm_intel` `i915` ioctl probe on Wayland SHM | Done (2026-11-27) |
| **0.1.4** | Call `efreet_cache_disable()` before `elm_init()` so `tam-keys` does not spawn `efreetd` (eliminating its `SO_REUSEPORT` stderr error) | Done (2026-11-27) |
| **0.1.5** | Style scrollbar thumbs in Tamarack sage-gray (and gold when dragged) via `elm_config_color_overlay_set` so they stand out clearly from the blue list selection highlight | Done (2026-11-27) |
| **0.1.6** | Switch scrollbar styling to `edje_color_class_set()` + `edje_color_class_apply()` so the sage-gray/gold scrollbar color actually overrides `elm_list`'s default blue thumb | Done (2026-11-27) |
| **0.1.7** | Fix HiDPI CSD shadow/viewport geometry on fractional-scaled monitors (`1.25×` Dell/MSI) by scaling actual Evas output buffer and `ecore_wl2` window geometry instead of clobbering the CSD shadow inset, and keep list scrollbars visible | Done (2026-11-27) |
| **0.1.8** | Constrain `ecore_wl2_window_opaque_region_set` to logical CSD geometry (eliminating black/ghosted shadow strip on `1.25×` monitors) and re-apply scrollbar color/policy after HiDPI scale changes | Done (2026-11-27) |
| **0.1.9** | Review fixes (W2): borderless opaque window so `tam-pane` frames it and 1.25× panels lose the duplicated/black strip (B2); list scrollbar restored after runtime rescale (B1); viewport destination sent only on change; Copy to Clipboard works without a 3 s freeze (B3); macro editor keeps edits and never reuses a stale recorded key (B4); honest Capture Mode status; shared JSON decoder with `\u` → UTF-8; markup-escaped list labels; headless 1.25× regression test | Done (2026-11-28) |

### Phase PH02: Physical keyboard board and chord composer view (0.2.x) — [P02-keyboard-board-and-chord-integration.md](plans/P02-keyboard-board-and-chord-integration.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.2.0** | Ta interface preview with `make UI=Ta` and a [parity checklist](plans/P05-ta-parity.md) | Desktop parity trial passed (2026-11-28). |
| **0.2.1** | Default UI is Ta; plain `make` / `make install` build and install `build/atom/tam-keys`; EFL remains `make UI=efl` | Done (2026-11-28). |
| **0.2.2** | Show `v` + `VERSION` as a pill in the Ta header so Meta+K shows which build is running | Done (2026-11-28). |
| **0.2.3** | Relink against rebuilt tam-atom 0.3.4 (B3 scroll translate) and always `make -C` atom before linking so Availability thumb drag cannot regress from a stale `libatom.a` | Done (2026-11-28). |
| **0.2.4** | Inset Availability table content so labels clear the scroller focus ring | Done (2026-11-28). |
| **0.2.5** | Build against `libtam` 0.20.7 | Done (2026-11-30) |
| **0.2.6** | Read JSON with `libtam`'s `tam_json` as JSONC | Done (2026-11-30) |
| **0.2.7** | Parse numbers with `libtam`'s strict `tam_parse` | Done (2026-11-30) |
| **0.2.8** | Support `ATOM_PREFIX` for isolated Ta builds | Done (2026-12-01) |
| **0.2.9** | Link libtam-keymap for Ta's shared Compose matcher | Done |
| **0.2.10** | Physical keyboard diagram tab rendering field-observed layouts (Lenovo Calliope, HP 15-f233wm, generic 104-key) with live evdev/XKB key highlighting and orphan-binding drawer | Planned |

### Phase PH03: Cross-application keymaps and interactive rebinding (0.3.x) — [P03-app-keymaps-and-rebinding.md](plans/P03-app-keymaps-and-rebinding.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **0.3.0** | Search and edit actions in one place (KB11) | Done (2026-12-24) |
| **0.3.1** | Preview the composer live (KB14) | Done (2026-12-24) |
| **0.3.2** | Browse application keys (KB24) | Done (2026-12-24) |
| **0.3.3** | Change key bindings (KB25) | Done (2026-12-24) |
| **0.3.4** | Stop reporting an action's own shortcut as a conflict | Done (2026-12-25). [W22](work/W22-own-shortcut-conflict) |
| **0.3.6** | The deadline for asking an application is a build value; tests no longer pause | Done (2026-12-25) |
| **0.3.10** | Close with the standard `Ctrl+Q` shortcut | Develop |
| **0.3.5** | Ask for a name and text when creating an action | Done (2026-12-25). [W23](work/W23-new-action-form) |

### Phase PH04: Retire Quickshell Keybinding Explorer (1.0.0) — [P04-retire-quickshell-explorer.md](plans/P04-retire-quickshell-explorer.md)

| Version | Milestone | Status |
| --- | --- | --- |
| **1.0.0** | Remove `src/desktop/shell/services/keybindings/` from Quickshell and make `tam-keys` the sole Tamlinux shortcut explorer (only on Fred's word) | Quickshell left Tamlinux in 0.7; the rest is planned |

## Next slice

The keyboard slices in [P03](plans/P03-app-keymaps-and-rebinding.md) are all
done. Fred's trials of importing and editing (KT3), sequences (KT4) and
Change keys passed on 2026-12-25, so PH03 is done. The keyboard diagram in
[P02](plans/P02-keyboard-board-and-chord-integration.md) is what remains
before 1.0.0.

## How a milestone is done

A milestone is done when its acceptance checks in the phase plan pass and
Fred has tried the build. When a milestone lands, bump `VERSION`, update
the phase plan's status, and update this roadmap in the same change.

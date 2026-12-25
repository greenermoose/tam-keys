# IPC and Wayland shortcut capture

## Querying bindings from `tam-pane`

When `$TAM_PANE_SOCKET` is set (or `$XDG_RUNTIME_DIR/tam-pane/$WAYLAND_DISPLAY.sock`
exists and `$HYPRLAND_INSTANCE_SIGNATURE` is unset), `src/backend.c`
connects directly to the Unix socket via `tam_sock_connect(path, 2000)` and
sends:

```text
binds\n
```

`tam-pane` replies with `OK\n`, zero or more tab-separated lines:

```text
bind\tmods=<Meta+Shift|none>\tkey=<keysym|code:N>\tlocked=<0|1>\taction=<action>\tdesc=<desc>
```

and `END\n`.

`src/model.c` (`tk_parse_pane_binds`) unescapes `\t`, `\n`, `\r`, and `\\`,
converts `mods` to the bitmask (`Shift=1`, `Ctrl=4`, `Alt=8`, `Meta=64`),
splits `action` into `dispatcher` and `arg` (mapping `spawn` to `exec` for
catalog compatibility while preserving the display dispatcher), and uses
`desc` as the human-readable description.

## Composer events

The graphical explorer keeps one more connection open and sends
`subscribe chord\n`. `src/ui_atom.c` watches it in the Ta loop, one read per
wakeup, and `src/composer.c` turns each `event\tchord.*` line into the
preview. There is no timer or polling. Reload reconnects.

- `next` items are `key:label`, joined by commas. A comma starts a new item
  only when a key name and `:` follow, so titles may contain commas.
- tam-pane cuts `next` at 255 bytes. The last item of a list that long is
  dropped and `matches` minus the items shown is reported as not shown.
- Outside a sequence only the match count is sent, not the matches.

## Wayland shortcut inhibition (`zwp_keyboard_shortcuts_inhibit_manager_v1`)

In Capture Mode (**Try a shortcut** or Macro **Record key**):

1. `src/inhibit.c` retrieves the `Ecore_Wl2_Window` from the Elementary
   window via `elm_win_wl_window_get(win)`, then obtains the underlying
   `struct wl_surface *` (`ecore_wl2_window_surface_get`) and
   `struct wl_display *` (`ecore_wl2_display_get(ecore_wl2_window_display_get)`),
   plus the default `struct wl_seat *` (`ecore_wl2_input_seat_get`).
2. On a private event queue (so the roundtrip does not dispatch EFL's
   own events from inside the call) it binds
   `zwp_keyboard_shortcuts_inhibit_manager_v1` (version 1), and a seat
   only if ecore_wl2 had none, then moves them to the default queue.
3. Calling `tk_inhibit_set(inh, true)` invokes
   `zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(mgr, surface, seat)`.
4. `tam-pane` (via `src/shortcuts_inhibit.c`) activates the inhibitor while
   the `tam-keys` surface holds keyboard focus and sends the `active`
   event. All compositor Lua bindings are bypassed and delivered directly to
   `tam-keys` Evas key-down/key-up handlers. `tam-keys` shows "Capture
   Active" only after that `active` event; until then, or after an
   `inactive` event (focus moved away), it says shortcuts still run, and
   without the protocol it says the compositor cannot capture them.
   While capture is active, Print and every other bound key reach
   `tam-keys`, so a screenshot cannot be taken from Capture Mode.
5. Calling `tk_inhibit_set(inh, false)` (or closing the window) calls
   `zwp_keyboard_shortcuts_inhibitor_v1_destroy(inhibitor)` and flushes the
   Wayland display so compositor shortcuts resume immediately.

## Application keys (`--binds`)

A program that can say what its keys do answers `name --binds` with one
line per key in effect, after the user's changes, and exits 0:

    context<TAB>key<TAB>action<TAB>title

Each field is non-empty UTF-8 without control characters. A key appears
once in a context. A program without the option exits 2.

The Applications tab asks a fixed list (`src/apps.c`): tam-clam,
tam-clif, tam-edit, tam-file, tam-last and tam-view. Each runs from
`PATH` with no shell and no input, for at most one second and 64 KiB.
One unreadable line rejects the whole answer, so a partial list never
passes for a complete one. Programs are asked when the tab is first
shown and again on reload, not at startup. The answer is only shown.

`tam-edit` 1.3.5 and `tam-file` 0.2.5 are the first to answer.

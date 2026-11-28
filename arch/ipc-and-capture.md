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

## Hyprland fallback

When running under Hyprland (`$HYPRLAND_INSTANCE_SIGNATURE` set),
`src/backend.c` runs `hyprctl binds` and `tam-menu-keybindings --scan` via
`tam_exec()` with a 5-second timeout and feeds both outputs to
`tk_explorer_records()`.

## Wayland shortcut inhibition (`zwp_keyboard_shortcuts_inhibit_manager_v1`)

In Capture Mode (**Try a shortcut** or Macro **Record key**):

1. `src/inhibit.c` retrieves the `Ecore_Wl2_Window` from the Elementary
   window via `elm_win_wl_window_get(win)`, then obtains the underlying
   `struct wl_surface *` (`ecore_wl2_window_surface_get`) and
   `struct wl_display *` (`ecore_wl2_display_get(ecore_wl2_window_display_get)`),
   plus the default `struct wl_seat *` (`ecore_wl2_input_seat_get`).
2. Using a `wl_registry` listener on that `wl_display`, it binds
   `zwp_keyboard_shortcuts_inhibit_manager_v1` (version 1).
3. Calling `tk_inhibit_set(inh, true)` invokes
   `zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(mgr, surface, seat)`.
4. `tam-pane` (via `src/shortcuts_inhibit.c`) activates the inhibitor while
   the `tam-keys` surface holds keyboard focus and sends the `active`
   event. All compositor Lua bindings are bypassed and delivered directly to
   `tam-keys` Evas key-down/key-up handlers.
5. Calling `tk_inhibit_set(inh, false)` (or closing the window) calls
   `zwp_keyboard_shortcuts_inhibitor_v1_destroy(inhibitor)` and flushes the
   Wayland display so compositor shortcuts resume immediately.

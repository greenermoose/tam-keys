# Fractional-scale rendering (`src/hidpi.c`)

EFL 1.28's `ecore_wl2` renders every window at buffer scale 1 and has no
`wp_fractional_scale_v1` support. On a 1.25x output (the MSI and Dell
panels) `tam-pane` would upscale that buffer and blur the text, so
`src/hidpi.c` does the scaling itself.

## How it works

1. Bind `wp_viewporter` and `wp_fractional_scale_manager_v1` on a private
   event queue, then move both to the default queue that `ecore_wl2`
   dispatches. Create a viewport and a fractional-scale object for the
   window's `wl_surface`.
2. On `preferred_scale` (scale x 120), call `elm_config_scale_set(s)`, size
   the canvas in physical pixels (logical size x s), and set the viewport
   destination to the logical size. The compositor then maps the buffer
   1:1 onto physical pixels.
3. Before every render (`EVAS_CALLBACK_RENDER_PRE`), after EFL has written
   its own physical-pixel window state, rewrite the xdg window geometry,
   opaque region and input region as `(0, 0, logical w, logical h)`. Send
   the viewport destination only when it changes; `ecore_wl2` already
   skips unchanged geometry and regions.
4. An `ecore_event_filter` multiplies this window's pointer coordinates
   (matched by `event_window`, the id `ecore_input_evas` routes by) and
   configure sizes by s, so hit-testing and resizing stay exact.

## Rules that keep it correct

- **The window is borderless and opaque** (`elm_win_borderless_set`,
  `elm_win_alpha_set(EINA_FALSE)`). `tam-pane` draws the border; the header
  row carries the title and Close button. An EFL client-side frame adds
  transparent shadow margins around the window, so the geometry and opaque
  region must be offset and scaled. Any error there declares transparent
  pixels opaque: `tam-pane` then skips drawing beneath them, the screen
  shows stale pixels (a duplicated strip), and a freeze screenshot, which
  renders into a fresh buffer, shows the same strip black. With no frame,
  every buffer is XRGB8888 and the opaque region is the whole surface.
- **Re-send scrollbar state after a rescale.** `elm_config_scale_set()`
  reloads every widget's Edje theme, but the scrollable interface only
  signals bar visibility when its cached state changes, so reloaded
  scrollers keep their default hidden bar. `refresh_scrollbars()` walks
  the Eo tree and toggles each non-OFF policy through OFF. Setting the same
  policy again does nothing (EFL ignores it), and
  `elm_interface_scrollable_reset_signals()` does not restore the bar.
- **The first frame is at scale 1.** The preferred scale arrives only once
  the mapped surface is on an output, so the window renders once at 1.0
  and then rescales. Moving between outputs of different scales rescales
  at runtime the same way.

## Test

`tests/test_hidpi_headless.sh` runs `tam-keys` on a headless `tam-pane`
output at 1.25x, captures it with `grim`, and checks that the list
scrollbar thumb is drawn (`tests/ppm_vrun.c` finds its colour), that the
window geometry equals the viewport destination, that buffers are
XRGB8888, and that the destination is not re-sent every frame.

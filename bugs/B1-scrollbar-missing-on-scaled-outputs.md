# B1: List scrollbar missing on 1.25x outputs

- **Status:** Verified
- **Severity:** medium
- **Affected versions:** 0.1.1 to 0.1.8
- **Fixed in:** 0.1.9
- **Reported:** 2026-11-27, by Fred
- **Found by:** Fred, on the MSI and Dell panels (the HP at 1.0 was fine)

## What happens

On an output scaled 1.25x the shortcut list shows no scrollbar thumb, and
the scrollbar column is gone: list rows run to the pane edge. At 1.0 the
thumb shows.

## What should happen

The thumb shows at every scale and after moving between outputs.

## Steps to reproduce

Run `tests/test_hidpi_headless.sh` against 0.1.8: it reports "list
scrollbar thumb missing at 1.25x". By hand: start `tam-keys` on a
`tam-pane` output with `scale = 1.25`.

## Cause

The runtime `elm_config_scale_set()` in `src/hidpi.c` reloads every
widget's Edje theme. The scrollable interface caches whether each bar is
shown and signals the theme only when that state changes, so the reloaded
scroller groups keep their default hidden bar. Starting at the same scale
with `ELM_SCALE=1.25` (no runtime change) shows the thumb. The 0.1.8
workaround set the same policy again, which EFL ignores.

## Fix and verification

`refresh_scrollbars()` in `src/hidpi.c` toggles every non-OFF scroller
policy through OFF after a rescale. Checked headless at 1.25x, and on
three outputs (1.25, 1.25, 1.0) moving the window from 1.0 to 1.25 and
back. Regression test: `tests/test_hidpi_headless.sh`. Not yet checked
on Fred's panels.

Verified 2026-11-28: Fred tried 0.1.9 (a901f9b, installed in
~/.local/bin) on his panels and reported: "Works."

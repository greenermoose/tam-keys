# B2: Duplicated strip on 1.25x outputs, black in screenshots

- **Status:** Verified
- **Severity:** medium
- **Affected versions:** 0.1.1 to 0.1.8
- **Fixed in:** 0.1.9
- **Reported:** 2026-11-27, by Fred
- **Found by:** Fred, on the MSI and Dell panels

## What happens

Part of the window looks duplicated on the 1.25x panels. Pressing Print
(`tam-capture-screenshot`, which freezes the screen first) turns that
duplicated part black.

## What should happen

The window draws cleanly, and the frozen screenshot matches the screen.

## Steps to reproduce

Not reproduced headless: headless outputs start black, so stale pixels
and black look the same. A protocol trace of 0.1.8 at 1.25x shows the
inputs to it: an ARGB buffer with transparent shadow margins (the EFL
client-side frame), a window geometry and opaque region derived from the
frame by rounding, and an input region still in physical pixels.

## Cause

Most likely the opaque region covers pixels that are transparent in the
buffer. `tam-pane` skips drawing beneath declared-opaque areas, so the
screen keeps stale pixels there; the freeze snapshot renders into a fresh
buffer, where the same area comes out black. This matches both symptoms.
It is inferred from the trace and the symptoms, not observed directly.

## Fix and verification

0.1.9 removes the EFL frame (`elm_win_borderless_set`) and makes the
window opaque (`elm_win_alpha_set(EINA_FALSE)`): buffers are XRGB8888 and
geometry, opaque and input regions are the whole surface in logical
pixels. `tests/test_hidpi_headless.sh` checks the geometry and buffer
format. Fred to confirm on the MSI and Dell, including a screenshot.

Verified 2026-11-28: Fred tried 0.1.9 (a901f9b, installed in
~/.local/bin) on his panels and reported: "Works."

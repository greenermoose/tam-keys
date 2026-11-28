# P05 · tam-keys on tam-atom (Ta)

**Status** 0.2.0 Ta desktop trial prepared. Fred’s results are pending.

Build with `make UI=Ta` and run `build/atom/tam-keys`. Plain `make` builds
the EFL app. Each row uses EFL 0.1.9 as the baseline. Try the desktop
checks at 1× and fractional scale before switching the default.

## Desktop trial

The trial build pairs tam-keys 0.2.0 with tam-atom 0.3.4 (`9c96cb1`).
It includes the [B5 layout fix](../bugs/B5-ta-content-stops-short.md)
and tam-atom's fixes for label clipping and slow thumb dragging.
The pinned `tam-macro` writer comes from Tamlinux `5a7a2d6`.
The trial binary at `build/ta-trial/atom/tam-keys` has SHA-256
`904f5fdfe6fb231bf98a7c38df0c0e1eb72a59a31382a96a9070774d171d5001`.
The core and macro workflow tests passed. Both sections mapped and closed
on isolated tam-pane at 1× and 1.25×.

1. In a terminal on the tam-pane desktop, run `sh ~/keys-try.sh`. Try
   the Shortcuts rows below with live bindings. Wait for **Shortcut
   inhibition active** before trying a bound key in capture.
2. Switch to Text Macros and try the editor, recording, and deletion. Paste
   the sample expansion into a second client and check both lines and accents.
   Each launch has a fresh temporary macro file. Saves exercise the writer
   with compositor reload disabled. Use `sh ~/keys-try.sh macros` to check
   opening directly into that section.
3. Run `sh ~/keys-try.sh empty` to check the empty views. Repeat at 1× and
   1.25×. Move the preview between outputs and check fast scrolling, divider
   drags, and resizing for stray rows or lines.
4. Report pass, fail, or skipped for the desktop checks below. For a failure,
   include the output, scale, and steps. After the last run, close the preview
   and use `sh ~/keys-off.sh` to remove the build and launchers.

## Parity checklist

| EFL 0.1.9 feature | Ta preview evidence and remaining check |
| --- | --- |
| Open Shortcuts or Text Macros with `--section` | Both sections mapped and auto-closed on headless tam-pane at 1× and 1.25×. |
| Live shortcut source and unavailable state | Headless startup exercised live IPC and an empty binding fixture. Check the empty presentation and reload on the desktop. |
| Search shortcuts with multiple terms | Shared model tests pass. Try search, no results, and clearing the query on the desktop. |
| Modifier filter | Shared model tests pass. Check the dropdown and combined filters on the desktop. |
| Group filter | Shared model tests pass. Check the dropdown and combined filters on the desktop. |
| Sort by action name or key | Shared model tests pass. Check displayed ordering and retained selection on the desktop. |
| Counts and reset | Check empty, one, and many results. Reset clears search, group, and modifier while preserving sort. |
| Shortcut list and split inspector | Offscreen regression checks that both browser tabs fill the window vertically. Verify this on the desktop. Check pointer selection, keyboard navigation, divider resize, and retention after filters or refresh. Selecting a row should never dispatch its binding. |
| Inspector metadata and executable path | Shared catalog and backend tests pass. Check action, keycaps, group, dispatcher, rationale, mnemonic, arguments, and path. |
| Availability table | Shared model tests and toolkit label clipping and thumb drag regressions pass. On the desktop, drag the thumb from top to bottom and back, scroll with the wheel or touchpad, and check that labels stay inside the border. Check available cells, other modifiers, unmodified and missing bindings, and Back. |
| Try a shortcut and inspect its match | Offscreen tests cover confirmed capture and matching by symbol and code. Check activation, focus loss, and cancellation on the desktop. |
| Macro list and search | Shared macro tests pass. Check description, shortcut, selection, search, and counts on the desktop. |
| Read-only multiline macro preview | Both a UTF-8 fixture and empty macros mapped and closed headlessly. Fixture stayed byte-identical. Check visible text and selection on the desktop. |
| Copy command or macro expansion | Wired to the Ta clipboard. Check paste into a second client, text-field selection, and unavailable clipboard feedback. |
| Add and validate a macro | Offscreen tests save and reload a UTF-8 multiline macro with the real writer. Check conflict and validation feedback on the desktop. |
| Edit a macro | Offscreen tests cover validation, renaming the original target, stale writes, and draft preservation. Try the editor on the desktop. |
| Record a macro key | Offscreen tests cover shifted physical codes, release order, dropped inhibition, cancel, and draft preservation. Check real-seat inhibition and Escape recording. |
| Delete a macro | Offscreen tests cover cancel, deletion, and stale-write rejection. Check the confirmation dialog on the desktop. |
| Browsing key bindings and focus | Check Ctrl+1/2/F/U/C/Q, slash, Meta+Backspace, Enter, list navigation, and Escape layering. Check Ctrl+N in Text Macros. |
| Keyboard scrolling in details and availability | Toolkit tests cover focus, page movement, and scroll bounds at 1× and 1.25×. Tab to the panes and check keyboard scrolling on the desktop. |
| Fractional scale | Headless output configuration and mapping pass at 1× and 1.25×. Check sharpness, scrollbars, and moving between outputs on the desktop. |
| CLI help, version, print, records, and timed close | Shared CLI. Both builds report 0.2.0 and agree on fixture print and records. Headless tests exercise timed close. |

The default EFL suite includes its original fractional-scale regression.
The Ta executable dynamically links libc and libm. Measure startup and
RSS against EFL once workflows are at parity.

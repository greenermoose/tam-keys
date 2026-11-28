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
| Search shortcuts with multiple terms | Fred verified multi-term search, no results, and clearing the query on the desktop. Shared model tests pass. |
| Modifier filter | Fred verified combined modifier and group filters on the desktop. Shared model tests pass. |
| Group filter | Fred verified combined modifier and group filters on the desktop. Shared model tests pass. |
| Sort by action name or key | Fred verified switching to Key and retaining that sort on reset. Shared model tests pass. Check retained row selection. |
| Counts and reset | Fred verified result counts, including zero, and reset restoring the full list while preserving sort. |
| Shortcut list and split inspector | Fred verified pointer and keyboard selection, inspector updates, divider resize, and no shortcut dispatch. Offscreen height regression passes. Check selection retention after filters or refresh. |
| Inspector metadata and executable path | Shared catalog and backend tests pass. Check action, keycaps, group, dispatcher, rationale, mnemonic, arguments, and path. |
| Availability table | Fred verified desktop scrolling after the 0.3.4 refresh. Shared model tests and toolkit label clipping and thumb drag regressions pass. Check available cells, other modifiers, unmodified and missing bindings, and Back. |
| Try a shortcut and inspect its match | Fred verified active inhibition, Meta+K matching without dispatch, Enter to inspect, focus loss and recovery, and Escape cancellation. Offscreen tests cover symbol and code matching. |
| Macro list and search | Fred verified description, shortcut, selection, search, and counts after adding and deleting. Shared macro tests pass. |
| Read-only multiline macro preview | Fred verified UTF-8 multiline text, text selection, and that typing leaves the preview unchanged. The fixture stayed byte-identical in headless checks. |
| Copy command or macro expansion | Fred verified copying the full UTF-8 macro into a second client. Check shortcut command copy and unavailable clipboard feedback. |
| Add and validate a macro | Fred verified the assigned-key warning, blank-expansion validation, and saving a two-line macro. Offscreen tests cover UTF-8 saves with the real writer. |
| Edit a macro | Fred verified editing and saving the description. Offscreen tests cover renaming the original target, stale writes, and draft preservation. |
| Record a macro key | Fred verified real-seat inhibition and press/release recording. Offscreen tests cover shifted physical codes, release order, dropped inhibition, cancel, and draft preservation. Check Escape recording on the desktop. |
| Delete a macro | Fred verified cancel and confirmation. Offscreen tests also cover stale-write rejection. |
| Browsing key bindings and focus | Check Ctrl+1/2/F/U/C/Q, slash, Meta+Backspace, Enter, list navigation, and Escape layering. Check Ctrl+N in Text Macros. |
| Keyboard scrolling in details and availability | Toolkit tests cover focus, page movement, and scroll bounds at 1× and 1.25×. Tab to the panes and check keyboard scrolling on the desktop. |
| Fractional scale | Headless output configuration and mapping pass at 1× and 1.25×. Check sharpness, scrollbars, and moving between outputs on the desktop. |
| CLI help, version, print, records, and timed close | Shared CLI. Both builds report 0.2.0 and agree on fixture print and records. Headless tests exercise timed close. |

The default EFL suite includes its original fractional-scale regression.
The Ta executable dynamically links libc and libm. Measure startup and
RSS against EFL once workflows are at parity.

# P05 · tam-keys on tam-atom (Ta)

**Status** 0.2.4 on dev; default UI is Ta. The 0.2.0 parity trial and
the 2026-11-28 current-build trial both passed; plain `make` builds
and installs the Ta app. EFL remains opt-in with `make UI=efl`.

Build with plain `make` (or `make UI=Ta`) and run `build/atom/tam-keys`.
`make UI=efl` builds the legacy EFL app. Each row uses EFL 0.1.9 as the
baseline. The checklist below was verified before the default switch.

## Desktop trial

The current trial pairs tam-keys 0.2.4 with tam-atom 0.3.4. It includes
the [B5 layout fix](../bugs/B5-ta-content-stops-short.md) and tam-atom's
fixes for label clipping and slow thumb dragging. The pinned `tam-macro`
writer comes from Tamlinux `5a7a2d6`. The trial Ta binary has SHA-256
`3a573b650869bb82ba1cdcbb688d1c4cef47a8bf5ac94bbf085874f92db261b6`;
`tam-macro` has SHA-256
`5cd8c622a98ea3c0e63ae63699727ab90807d39984f104b092291d5cabf186fa`.
The core and macro workflow tests passed. Both sections mapped and closed
on live tam-pane. The agent drove search, section switching, the editor,
reload and clean close. Fred checked divider drags, hover tooltips,
Availability thumb drag and output moves, then confirmed "Everything
looked good" (W9).

The earlier 0.2.0 trial paired tam-keys 0.2.0 with tam-atom 0.3.4
(`9c96cb1`). Its Ta binary had SHA-256
`904f5fdfe6fb231bf98a7c38df0c0e1eb72a59a31382a96a9070774d171d5001`.
Both sections mapped and closed on isolated tam-pane at 1× and 1.25×.

1. On the tam-pane desktop, run the short `keys-try.sh` launcher. Try
   the Shortcuts rows below with live bindings. Wait for **Shortcut
   inhibition active** before trying a bound key in capture.
2. Switch to Text Macros and try the editor, recording, and deletion. Paste
   the sample expansion into a second client and check both lines and accents.
   Each launch has a fresh temporary macro file. Saves exercise the writer
   with compositor reload disabled. Use the `macros` launch option to check
   opening directly into that section.
3. Use the `empty` launch option to check the empty views. Repeat at 1× and
   1.25×. Move the preview between outputs and check fast scrolling, divider
   drags, and resizing for stray rows or lines.
4. Report pass, fail, or skipped for the desktop checks below. For a failure,
   include the output, scale, and steps. After the last run, close the preview
   and use `keys-off.sh` to remove the build and launchers.

## Parity checklist

| EFL 0.1.9 feature | Ta preview evidence |
| --- | --- |
| Open Shortcuts or Text Macros with `--section` | Both sections mapped and auto-closed on headless tam-pane at 1× and 1.25×. |
| Live shortcut source and unavailable state | Headless startup exercised live IPC. Offscreen, Ctrl+U transitioned from live results to zero results and back. The empty Availability view reported that no bindings were available. |
| Search shortcuts with multiple terms | Fred verified multi-term search, no results, and clearing the query on the desktop. The current-build trial narrowed 210 bindings to 5 with `terminal` (W9). Shared model tests pass. |
| Modifier filter | Fred verified combined modifier and group filters on the desktop. Shared model tests pass. |
| Group filter | Fred verified combined modifier and group filters on the desktop. Shared model tests pass. |
| Sort by action name or key | Fred verified switching to Key and retaining that sort on reset. Offscreen checks verified retaining the selected binding when sorting. |
| Counts and reset | Fred verified result counts, including zero, and reset restoring the full list while preserving sort. |
| Shortcut list and split inspector | Fred verified pointer and keyboard selection, inspector updates, divider resize, and no shortcut dispatch. Offscreen checks verified selection retention across filters and refresh. |
| Inspector metadata and executable path | Offscreen checks verified action, keycaps, group, dispatcher, explanation, rationale, mnemonic, arguments, and resolved path against a fixture. |
| Availability table | Fred verified desktop scrolling, thumb drag and output moves after the 0.3.4 refresh and current-build trial (W9). Offscreen checks verified filled and missing cells, other modifier combinations, unmodified shortcuts, and Back. |
| Try a shortcut and inspect its match | Fred verified active inhibition, Meta+K matching without dispatch, Enter to inspect, focus loss and recovery, and Escape cancellation. Offscreen tests cover symbol and code matching. |
| Macro list and search | Fred verified description, shortcut, selection, search, and counts after adding and deleting. Shared macro tests pass. |
| Read-only multiline macro preview | Fred verified UTF-8 multiline text, text selection, and that typing leaves the preview unchanged. The fixture stayed byte-identical in headless checks. |
| Copy command or macro expansion | Fred verified copying the full UTF-8 macro into a second client. An offscreen check verified the command payload passed to the same clipboard API and both success and unavailable feedback. |
| Add and validate a macro | Fred verified the assigned-key warning, blank-expansion validation, and saving a two-line macro. Offscreen tests cover UTF-8 saves with the real writer. |
| Edit a macro | Fred verified editing and saving the description. Offscreen tests cover renaming the original target, stale writes, and draft preservation. |
| Record a macro key | Fred verified real-seat inhibition and press/release recording. Offscreen tests cover recording Escape, shifted physical codes, release order, dropped inhibition, cancel, and draft preservation. |
| Delete a macro | Fred verified cancel and confirmation. Offscreen tests also cover stale-write rejection. |
| Browsing key bindings and focus | Current-build trial exercised Ctrl+2, Ctrl+N open then Escape close, Ctrl+U reload, and clean close (W9). Offscreen checks exercised Ctrl+1/2/F/U/C/Q/N, slash, Meta+Backspace, Enter, list navigation, and Escape in search, Availability, and the macro editor. |
| Keyboard scrolling in details and availability | Offscreen checks exercised Tab to the inspector, Page Down and Home there, and Page Down, End, and Home in Availability at 1× and 1.25×. |
| Fractional scale | A mapped Ta window moved 1× → 1.25× → 1× on isolated outputs and kept correct pane heights and padding. Fred confirmed that text and scrollbars looked good on his physical displays, and checked output moves in the current-build trial (W9). |
| CLI help, version, print, records, and timed close | Shared CLI. The current Ta build reports 0.2.4; the earlier parity trial compared both builds at 0.2.0. Headless tests exercise print, records and timed close. |

The default EFL suite includes its original fractional-scale regression.
The current Ta executable still dynamically links libc and libm. In the
earlier 0.2.0 trial, five alternating launches per interface on isolated
tam-pane at 1× gave a median time to map of 15.4 ms for Ta and 278.4 ms
for EFL. Median process RSS measured 200 ms after mapping was 10.7 MiB
for Ta and 56.4 MiB for EFL.

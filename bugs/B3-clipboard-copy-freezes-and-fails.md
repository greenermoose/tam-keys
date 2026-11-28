# B3: Copy to Clipboard freezes for 3 seconds and copies nothing

- **Status:** Verified
- **Severity:** high
- **Affected versions:** 0.1.0 to 0.1.8
- **Fixed in:** 0.1.9
- **Reported:** 2026-11-28, by review (Claude)
- **Found by:** code review of src/backend.c

## What happens

"Copy to Clipboard" and Ctrl+C freeze the window for 3 seconds, report
failure, and leave the clipboard empty.

## What should happen

The text is on the clipboard at once.

## Steps to reproduce

`tests/test_backend.c` (`test_copy_clipboard_returns_promptly`) fails
against 0.1.8. In a headless `tam-pane`, `tk_backend_copy_clipboard()`
took 3.0 s and `wl-paste` printed "Nothing is copied".

## Cause

`wl-copy` forks a child that serves the clipboard. Run through
`tam_exec()`, that child inherited the stdout pipe, so `tam_exec()`
waited out its deadline and then killed the process group, including the
clipboard server.

## Fix and verification

`tk_backend_copy_clipboard()` now passes the text on stdin and runs
`wl-copy` through `/bin/sh -c 'exec "$0" >/dev/null 2>&1'`, so the call
returns when the parent exits and the text never reaches the shell.
Headless: 0.06 s, and `wl-paste` returned the exact text, including
shell metacharacters and a newline.

Verified 2026-11-28: Fred tried 0.1.9 (a901f9b, installed in
~/.local/bin) on his panels and reported: "Works."

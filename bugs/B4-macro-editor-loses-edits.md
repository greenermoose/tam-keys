# B4: Macro editor drops edits and can overwrite another macro

- **Status:** Verified
- **Severity:** critical
- **Affected versions:** 0.1.0 to 0.1.8
- **Fixed in:** 0.1.9
- **Reported:** 2026-11-28, by review (Claude)
- **Found by:** code review of src/ui.c

## What happens

1. A key recorded with "Record key" stays in `macro_edit_key` after the
   editor closes. Editing another macro later prefills that stale key;
   saving moves the macro onto it and replaces the macro already there.
2. "Record key" rebuilds the editor afterwards, wiping the description
   and text typed so far.
3. A failed save rebuilds the editor from the stored macro, wiping the
   edits.

## What should happen

Each editor session starts from the macro being edited; recording a key
changes only the key; a failed save keeps what was typed and shows why.

## Steps to reproduce

Add a macro, record key X, save. Select another macro on key Y, Edit:
the key field shows X. Save: macro Y is now on X and the old X is gone.

## Cause

Mode changes were scattered `snprintf` calls; only "add" cleared the
recorded key. The key-up handler and the save-failure path called
`rebuild_macro_right_pane()`.

## Fix and verification

`set_macro_editor_mode()` opens and closes the editor and always clears
the recorded key. The key-up handler fills in only the key entry (the
editor widgets stay alive behind the capture view). A failed save updates
only the error banner. Checked by reading; the UI needs Fred to try it
(headless `tam-pane` has no keyboard or pointer to drive it).

Verified 2026-11-28: Fred tried 0.1.9 (a901f9b, installed in
~/.local/bin) on his panels and reported: "Works."

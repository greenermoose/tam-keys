# Code taken from other projects

This file lists every piece of code tam-keys takes from another project.
An idea taken without its code goes in `ideas/`, not here.

## Modifier names, key renames, and static web-app rows

- **Project:** Omarchy (`omacom/omarchy`, via `tamlinux/src/desktop/shell/services/keybindings/KeybindingsModel.js`) — <https://github.com/basecamp/omarchy>
- **License:** MIT
- **Source:** `bin/omarchy-menu-keybindings` in Omarchy 4.0.4 (via `KeybindingsModel.js` in `tamlinux`)
- **Here:** `src/model.c` (`MODS_TEXT`, `KEY_RENAMES`, `MOUSE_NAMES`, and `STATIC_ROWS`)
- **Changes:** Translated from JavaScript tables in `KeybindingsModel.js` into static C17 lookup tables in `src/model.c`, using Tamlinux's `Meta` modifier naming.
- **Taken:** 2026-11-27

## How to record a piece

One section per piece, newest last:

    ## <what it is>

    - **Project:** name and URL
    - **License:** the project's license
    - **Source:** file path in the project, and the commit it came from
    - **Here:** the file or files it now lives in
    - **Changes:** how it was rewritten or reshaped, and why
    - **Taken:** YYYY-MM-DD

Add the project's copyright notice to `COPYRIGHT` in the same commit.
When upstream fixes a bug in code we took, check whether our copy has
the same bug, and record what we did in `bugs/`.

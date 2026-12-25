# P03: One place to find and change keys (0.3.x)

**Status:** done 2026-12-25, 0.3.0 to 0.3.4, after Fred's trials. KB11 (`0.3.0`) and KB14 (`0.3.1`)
are done, as are KB24 (`0.3.2`) and KB25 (`0.3.3`).

## Goal

Browse effective desktop and application actions. Link their human
explanations in `keys/keybindings.md`. Edit overrides through shared
validation and show what actually wins in each context.

## Design

- The actions file is the single source. Read and save it through libtam,
  never by writing an old snapshot over newer fields.
- Meta belongs to the desktop, Meta+Alt to macros, Ctrl and Alt to
  applications. Bindings use at most three physical keys.
- Refuse keys the Linux console or terminals swallow: `Alt+Left`,
  `Alt+Right`, `Alt+F1` to `Alt+F12`, `Alt+[` and `Alt+]`.
- tam-clif has four contexts, so application keys are grouped by context.
- An application stays responsible for its own commands.

## Slices

One prompt does one slice. Take the first `todo` slice whose needs are done.
The [slice
order](https://github.com/greenermoose/tamlinux/blob/dev/plans/P40-keyboard-actions.md#slice-order)
covers the other repositories. If other work has taken a version, use the
next free one and keep the KB number.

### KB11 — Search and edit actions in one place (0.3.0)

- **Status:** done 2026-12-24, 0.3.0 ([W18](../work/W18-actions-search-and-edit))
- **Who:** agent
- **Needs:** KB08, KB10
- **Claim:** src/backend.c, src/macros.c, src/model.c, src/ui_atom.c,
  include/, tests/
- **Do:** Read the actions file when it exists and macros.json when it does
  not. Search by title, ID or trigger. Show every way to reach an action,
  its context, conflicts and why it may be unavailable. Save through the
  libtam writer and refuse a stale edit. Mark commands apart from text.
- **Check:** make test, including the headless Ta workflow test.
- **Done when:** One edited signature changes for every route. Adding a
  taken chord names both owners and needs an explicit replacement. A stale
  save loses nothing.

### KB14 — Preview the composer live (0.3.1)

- **Status:** done 2026-12-24, 0.3.1 ([W19](../work/W19-composer-preview))
- **Who:** agent
- **Needs:** KB11, KB13
- **Claim:** src/, tests/
- **Do:** Subscribe to tam-pane's chord events and show the same steps, next
  keys and titles. Clear on cancel, focus change, lock and reload. Never
  subscribe to typed text.
- **Check:** make test with recorded composer events.
- **Done when:** The preview matches the recorded composer state at every
  step and clears with it.

### KB24 — Browse application keys (0.3.2)

- **Status:** done 2026-12-24, 0.3.2 ([W20](../work/W20-application-keys))
- **Who:** agent
- **Needs:** KB14
- **Claim:** src/, tests/, arch/
- **Do:** Read each application's effective bindings from its own records
  option, grouped by context. Skip programs that do not offer one and say
  so. Link to the written explanation in keys/keybindings.md.
- **Check:** make test with recorded output from two applications.
- **Done when:** The list shows what is really bound after user changes.
  Applications keep ownership of their commands.

### KB25 — Change key bindings (0.3.3)

- **Status:** done 2026-12-24, 0.3.3 ([W21](../work/W21-change-keys)). Covers
  the shared actions file; application keys stay read-only because the
  applications do not read it yet.
- **Who:** agent
- **Needs:** KB24
- **Claim:** src/, tests/
- **Do:** Capture a chord, check the three-key limit, modifier ownership and
  keys that consoles swallow, show conflicts, then save through the libtam
  writer.
- **Check:** make test, including stale and refused edits.
- **Done when:** Comments and other bindings survive a save. Refusals name
  the rule. Undo restores the previous binding.

## Acceptance

- Users can inspect both compositor (`Meta`) and application (`Ctrl` /
  `Alt`) bindings in one unified explorer.
- User overrides write atomically and preserve existing comments and
  unrelated bindings.

## Dependencies

- libtam's action parser and writer (libtam P10).
- A records option in each application, so the list shows what is really
  bound. `keys/keybindings.md` stays the human explanation.

## Risks

- Avoiding silent overwrites of hand-written Lua or INI config files;
  mitigate by keeping user overrides in dedicated included files.

## Open points

- None. KB24 settled the records option: `--binds`, one line per key in
  effect, as context, key, action and title separated by tabs
  ([arch/ipc-and-capture.md](../arch/ipc-and-capture.md)).

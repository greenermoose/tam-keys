# Data structures

All core structures are defined in `include/tam_keys.h` and owned explicitly
by callers (no hidden mutable globals in the model).

## `tk_bind_t` (raw compositor binding)

- `uint32_t modmask`: modifier bitmask (`Shift = 1`, `Ctrl = 4`, `Alt = 8`,
  `Meta = 64`).
- `char key[TK_MAX_KEY]`: normalized key token (`K`, `Return`, `code:10`,
  `mouse:272`).
- `char description[TK_MAX_FIELD]`: human-readable label from `tam-pane`
  `desc=` or Hyprland `description:`.
- `char dispatcher[TK_MAX_KEY]`: dispatcher kind (`spawn`, `exec`, `close`,
  `tag`, `lua`, `__lua`, etc.).
- `char arg[TK_MAX_FIELD]`: dispatcher argument or command string.
- `bool locked`: whether the binding is active while the session is locked.

## `tk_row_t` (explorer row)

- `char display[TK_MAX_FIELD]`: padded 35-col `"combo -> does"` summary line
  used by `--print` and `--records`.
- `char does[TK_MAX_FIELD]`: action title (`description` if non-empty, else
  cleaned `actionText(dispatcher, arg)`).
- `char combo[TK_MAX_KEY]`: formatted chord (`"Meta Shift + W"`).
- `char chord[TK_MAX_CHORD_PARTS][64]` and `size_t chord_len`: individual
  pill badges (`["Meta", "Shift", "W"]`).
- `uint32_t modmask` and `char key[TK_MAX_KEY]`.
- `char group[32]`: `"Workspaces"`, `"Windows"`, `"Media and display"`,
  `"Applications"`, or `"Other"`.
- `char dispatcher[TK_MAX_KEY]` and `char arg[TK_MAX_FIELD]`.
- `char explanation[TK_MAX_FIELD]`: `"What it does"` from catalog or
  curated fallback table.
- `char rationale[TK_MAX_FIELD]`: `"Why this shortcut (suggested)"` from
  catalog.
- `char mnemonic[TK_MAX_FIELD]`: `"Remember it"` from catalog.
- `bool unlabeled`: true for unlabeled compositor Lua callbacks.

## `tk_catalog_entry_t` (metadata catalog item)

- `uint32_t mask`
- `const char *key`
- `const char *dispatcher`
- `const char *arg`
- `const char *action`
- `const char *why`
- `const char *mnemonic`

The 244 shipped entries live in `src/catalog.c`; optional user entries are
loaded from `$XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json` and
searched before the built-in table.

## `tk_availability_t` (5-column Meta matrix)

- `tk_avail_row_t *rows` (`size_t nrows`): each row has `key`, display
  `label` (`[` for `BRACKETLEFT`, `PrtSc` for `PRINT`, etc.), and four cell
  strings for `Meta` (`64`), `Meta + Alt` (`72`), `Meta + Ctrl` (`68`), and
  `Meta + Shift` (`65`).
- `tk_row_t *other` (`size_t nother`): bindings with other modifier masks
  or unmodified keys.

## `tk_macro_t` (`Meta + Alt` text macro)

- `char key[TK_MAX_KEY]`: canonical uppercase XKB key identity (`M`,
  `RETURN`, `SLASH`, `PRIOR`, `CODE:10`).
- `char description[TK_MAX_FIELD]`: optional label.
- `char *text`: heap-allocated expansion text (`1..10000` UTF-8 bytes).
- `char combo[TK_MAX_KEY]`: `"Meta + Alt + <KEY>"`.

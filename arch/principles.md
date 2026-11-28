# Design principles

`tam-keys` follows the same engineering principles as `tam-pane`,
`tam-last`, and `libtam`:

1. **Pure logic separated from the toolkit.** Parsing compositor bindings,
   joining the curated and user metadata catalogs, natural sorting,
   filtering, computing the 5-column availability matrix, matching
   captured keycodes, and validating text macros live in pure C17 modules
   (`src/model.c`, `src/catalog.c`, `src/macros.c`) with zero EFL or
   Wayland headers. They are unit-tested directly without a display.
2. **Never execute a shortcut while exploring or capturing.** Selecting a
   row or pressing a chord in Capture Mode only inspects the binding.
   Capture Mode uses `zwp_keyboard_shortcuts_inhibit_manager_v1` scoped to
   the focused `tam-keys` surface and releases the inhibitor immediately on
   focus loss, mode exit, or window close.
3. **Exact metadata matching (no fabricated explanations).** A catalog
   entry attaches to a live binding only when `modmask`, `key`,
   `dispatcher`, and `arg` all match. If a user changes a command or adds a
   custom binding without a matching entry in
   `$XDG_CONFIG_HOME/tamlinux/keybindings-metadata.json`, `tam-keys` shows
   the real command and an honest `"No explanation recorded for this
   binding."` fallback.
4. **Native IPC and `libtam` primitives.** Under `tam-pane`, `tam-keys`
   queries `$TAM_PANE_SOCKET` directly over a Unix domain socket via
   `libtam` (`tam_sock_connect`, `tam_sock_read_line`) and resolves
   executable paths via `tam_which()` without spawning a shell.
5. **Bounded inputs everywhere.** Input texts are capped (`TK_MAX_TEXT = 4
   MiB`, `TK_MAX_BINDS = 4096`, `TK_MAX_FIELD = 1024`,
   `TK_MAX_MACRO_TEXT = 10000`), and malformed JSON or IPC lines are
   ignored without crashing.
6. **Plain Make.** No external build generators; `make`, `make test`,
   `make sanitize`, and `make install` work out of the box.

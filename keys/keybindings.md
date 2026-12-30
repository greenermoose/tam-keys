# tam-keys keybindings

`tam-keys` follows the
[Tamlinux keybinding standard](https://github.com/greenermoose/tam-idol/blob/dev/keys/keybindings.md).

## Desktop launch binding (`tam-pane`)

The `tam-pane` desktop launches `tam-keys` (`Keybindings`) on `Meta+K`.

## Application bindings inside `tam-keys`

- `Ctrl + 1` switches to the **Shortcuts** tab and focuses the search bar.
- `Ctrl + 2` switches to the **Text Macros** tab and focuses the macro
  search bar.
- `Ctrl + 3` switches to the **Applications** tab, which lists the keys
  each program reports with `--binds`.
- `Ctrl + F` or `/` focuses the active section's search field.
- `Ctrl + U` reloads live bindings from the compositor and refreshes
  `macros.json` and `keybindings-metadata.json`. Once the Applications
  tab has been shown, it also asks the programs again.
- `Ctrl + C` copies the selected shortcut's command or the selected text
  macro's expansion text to the clipboard. On the Applications tab it
  copies the selected key.
- `Ctrl + N` opens the **Add Text Macro** editor when on the Text Macros
  tab.
- `Ctrl + Z` undoes the last save of the actions file, when the file has
  not changed since and no search field has focus.
- `Up`, `Down`, `PageUp`, `PageDown`, `Home`, and `End` navigate the
  shortcut or macro list (and scroll the detail inspector or availability
  table when focused).
- `Enter` on the search field moves focus to the shortcut list; `Enter` in
  **Try a shortcut** capture mode jumps to and highlights the captured
  shortcut in the main list. Selecting or capturing a shortcut never
  executes its command.
- `Escape` peels one layer at a time:
  1. Closes the macro add/edit form or delete confirmation prompt.
  2. Clears a non-empty macro search query.
  3. Exits **Try a shortcut** capture mode (unless recording a macro key,
     where `Escape` can be recorded and the **Cancel recording** button
     stops recording).
  4. Closes the **Availability table** view back to the shortcut list.
  5. Clears a non-empty shortcut search query.
  6. Closes `tam-keys` when already at the top-level browsing state.
- `Ctrl + Q` closes `tam-keys` immediately when it is not actively
  capturing shortcuts.

In 0.3.10, `Ctrl+Q` replaces `Meta+Backspace` as the close shortcut.
The Close button and `Escape` from the top-level view still close the window.

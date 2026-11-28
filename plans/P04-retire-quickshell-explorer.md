# P04: Retire Quickshell Keybinding Explorer (1.0.0)

**Status:** not started (planned; moves only on Fred's word)

## Goal

Retire the Quickshell QML Keybinding Explorer service
(`tamlinux/src/desktop/shell/services/keybindings/`) once `tam-keys` is
proven across daily use in `tam-pane`.

## Versions

- **1.0.0** Remove the Quickshell keybindings service, point all menu
  entries and `tam-menu-keybindings` unconditionally to `tam-keys`, and
  ship `tam-keys` as Tamlinux's sole shortcut and macro explorer.

## Acceptance

- All desktop keybinding and macro workflows run through `tam-keys`
  without Quickshell IPC dependencies.
- Fred explicitly authorizes retiring the Quickshell service.

## Dependencies

- Removes Quickshell runtime requirement for shortcut exploration.

## Risks

- Scripts calling `tam-shell keybindings records`; mitigate by keeping
  `tam-menu-keybindings --print` backed by `tam-keys --print`.

## Open points

- Awaiting Fred's word after dogfooding PH01–PH03.

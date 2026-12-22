# P02: Physical keyboard board and chord composer view (0.2.x)

**Status:** 0.2.9. The keyboard diagram is planned as 0.2.10. The composer
preview moved to 0.3.1 (KB14 in [P03](P03-app-keymaps-and-rebinding.md)).

## Goal

Integrate the physical keyboard diagram visualizer from `fred.keyboard`
and a live `tam-pane` one-handed chord composer preview into `tam-keys`.

## Versions

- **0.2.0** [Ta browsing preview and parity checklist](P05-ta-parity.md).
- **0.2.1** Default UI is Ta; EFL remains `make UI=efl`.
- **0.2.2** Ta header version pill (`v` + `VERSION`).
- **0.2.3** Relink against tam-atom 0.3.4; Makefile always rebuilds atom before linking.
- **0.2.4** Inset Availability table content so labels clear the scroller focus ring.
- **0.2.10** Physical keyboard layout canvas rendering
  field-observed keyboard geometries (Lenovo Calliope, HP 15-f233wm, and
  generic 104-key fallback), tinting bound keys, highlighting pressed
  keys live, and listing orphan bindings (`F13`–`F24`, media keys not on
  the attached board).
## Acceptance

- Physical keyboard diagram renders accurately for detected USB/PS2
  boards and falls back cleanly to the generic 104-key layout.
- Hovering or clicking a key on the diagram filters and inspects all
  chords bound to that physical keycode or symbol.

## Dependencies

- None beyond PH01.

## Risks

- Keeping custom canvas drawing crisp across fractional HiDPI scales in
  EFL; mitigate by scaling Evas canvas geometry with the window's scale
  factor.

## Open points

- Whether `fred.keyboard` bar widget launches `tam-keys --section board`
  once `0.2.10` lands.

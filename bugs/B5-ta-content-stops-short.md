# B5: Ta panes leave a large blank area below the content

- **Status:** Verified
- **Severity:** medium
- **Affected versions:** 0.2.0 Ta desktop trial before the layout fix
- **Fixed in:** 0.2.0 Ta desktop trial refresh
- **Reported:** 2026-11-28, by Fred

## What happens

The Shortcuts list and inspector stop well above the window bottom,
leaving roughly the lower third blank on a 1.25× output.

## What should happen

The panes fill the window below the toolbar, with the normal bottom
padding.

## Steps to reproduce

Open Shortcuts with live bindings in the original Ta trial build on a
1.25× output.

## Cause

The outer column had no expansion weight. Its panes could fill the
column, but the column only received its preferred height.

## Fix and verification

Give the outer column an expansion weight. The
[offscreen regression](../tests/test_atom_workflows.c) fails on the old
layout and checks the list and inspector heights in both browser tabs.
The [trial checklist](../plans/P05-ta-parity.md) identifies the rebuilt
binary. Fred verified the physical-display appearance in the 0.2.0
desktop trial.

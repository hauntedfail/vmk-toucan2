# ADR 0001: Ctrl/GUI exchange at the final HID report

* Status: accepted
* Date: 2026-10-26
* Context: Toucan2 ZMK v0.3 firmware, ZMK Studio in use, existing stored
  keymap and pairings must survive the update.

## Decision

Implement the "Toggle Ctrl GUI" feature as an in-tree ZMK module that wraps
the two HID report getters
(`zmk_hid_get_keyboard_report()`, and conditionally
`zmk_hid_get_boot_report()`) with `-Wl,--wrap`, returning a copy of the report
whose Ctrl/GUI modifier bits are exchanged while a persisted boolean is set.
Provide a zero-argument `zmk,behavior-cg-toggle` behavior (and on/off
variants) for ZMK Studio.

## Why

* Requirement coverage: every Ctrl/GUI producer feeds the same modifier byte
  of the keyboard report, so key presses, Mod-Tap holds, sticky keys, macros,
  combos, `&kt`, key repeat, embedded modifiers and trackpad input-processor
  bindings are covered without touching behaviors or the keymap.
* Requirement safety: the logical HID state (modifier reference counts,
  press/release pairing) is never modified, so toggling while modifiers are
  held cannot lose releases or leave modifiers stuck. The feature is
  layer-independent by construction.
* Compatibility: no existing behavior is replaced or renamed, the built-in
  keymap is byte-identical to upstream, and only three new behaviors are added
  to the devicetree. ZMK v0.3's settings-table behavior local IDs therefore
  keep resolving the stored Studio keymap.
* Small, reviewable surface: one behavior driver file, one report wrapper
  file, one pure-function header, one DT binding, one DT include, two config
  overlays. Delta vs the upstream build: +820 bytes flash, +88 bytes RAM.

## Consequences

* The module must be compiled into the firmware (ZMK Studio can assign the
  behavior but not add it to an old firmware).
* The `--wrap` mechanism is a build-level dependency; the build verification
  script checks the link line and the ELF symbols so a silent regression is
  caught at build time.
* Persistence needs `CONFIG_SETTINGS` (present on the Studio-enabled left
  half); the state is global across outputs, not per BLE profile.
* Pinned to ZMK v0.3 / Zephyr v3.5.0+zmk-fixes. A future ZMK that changes the
  report emission points would need the wrapper adjusted.
* The exchange applies to keycodes with embedded Ctrl/GUI bits too (e.g.
  `LC(A)` → GUI+A), including the upstream trackpad gesture chords; this is
  intended and matches QMK `CG_TOGG`.

## Alternatives

| Alternative | Why not chosen |
| --- | --- |
| Adopt `kot149/zmk-layout-shift` as shipped | Its `&kp` override adds a `label`, changing the `key_press` device name and therefore the Studio local ID of every saved `&kp` binding; the override path is untested upstream; coverage gaps (`&kt`, key repeat). See `docs/research/layout-shift-compat.md`. |
| Patch `zmk-layout-shift` minimally (~10–15 lines) | Feasible (drop the label, fix instance handling, add a test) but still a fork of an untagged external dependency and still keycode-level, so the `&kt`/key-repeat gaps remain. |
| Event-level transform (wrap `raise_zmk_keycode_state_changed` or prepend a keycode listener) | Listener ordering is link-order dependent in v0.3, several behaviors capture/re-raise events (double-transform risk), and mid-press toggling needs its own pairing logic. |
| Replace `&kp` with a custom behavior | Changes behavior identity/parameters for every key, risks saved Studio keymaps and is far larger than needed. |
| Per-layer swap / duplicated layers | The requirement explicitly excludes this. |

## References

* `docs/DESIGN.md` — design and coverage discussion
* `docs/research/zmk-pipeline-coverage.md` — source trace of all HID paths
* `docs/research/layout-shift-compat.md` — evaluation of the candidate module
* `docs/VERIFICATION.md` — verification evidence

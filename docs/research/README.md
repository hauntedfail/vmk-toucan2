# Research documents

These two documents are the independent analyses that were written before and
during the implementation. They are kept as evidence for the design decisions
recorded in [../DESIGN.md](../DESIGN.md) and
[../decisions/0001-ctrl-gui-swap-at-hid-report.md](../decisions/0001-ctrl-gui-swap-at-hid-report.md).

* `layout-shift-compat.md` — compatibility and coverage analysis of the
  candidate external module `kot149/zmk-layout-shift`, leading to the decision
  not to adopt it.
* `zmk-pipeline-coverage.md` — source-level trace of every HID report path in
  ZMK v0.3, the Studio behavior/local-ID mechanism and the settings mechanics,
  used to verify the report-level design.

The analyses were made against local read-only clones
(`/Users/vvx/toucan2-zmk-build/reference/...`, machine-specific) at the
revisions recorded in each document. The final implementation differs from the
sketches in those documents in two small ways; the authoritative description is
[../DESIGN.md](../DESIGN.md):

1. the final implementation includes the behavior dtsi from the per-half config
   overlays `config/toucan_left.overlay` / `config/toucan_right.overlay`
   instead of the shared `config/toucan.overlay`, because the shared-name
   selection in ZMK v0.3 depends on an implementation quirk (documented in
   `zmk-pipeline-coverage.md`); and
2. persistence uses a short module-local debounce
   (`CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS`, 1000 ms by default) plus a flush when
   entering deep sleep, instead of the 60 s global
   `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` (the reasoning is in both documents and
   implemented in `src/cg_toggle.c`).

The described QMK `CG_TOGG` behaviour and the requirements mapping are
unaffected by these two differences.

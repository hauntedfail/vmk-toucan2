# Changes relative to upstream

Upstream base: beekeeb/zmk-keyboard-toucan2 commit `6882c95bec5be89988e90feb621f78a7511e9ed7`

## Added files (functional)

- `CMakeLists.txt`
- `Kconfig`
- `src/cg_toggle.c`
- `src/cg_toggle.h`
- `src/cg_toggle_report.c`
- `src/cg_zoom.c` (pinch zoom: F20 marker + standard chord fallback)
- `src/cg_nav.c` (OS-aware browser back/forward behavior)
- `dts/cg_toggle.dtsi`
- `dts/bindings/behaviors/zmk,behavior-cg-toggle.yaml`
- `dts/bindings/behaviors/zmk,behavior-cg-zoom.yaml`
- `dts/bindings/behaviors/zmk,behavior-cg-nav.yaml`
- `config/toucan_left.overlay`
- `config/toucan_right.overlay`

## Modified files (functional)

- `boards/shields/toucan/toucan.dtsi` — `zip_zoom_mapper` bindings now use the
  OS-aware `&cg_zoom_out` / `&cg_zoom_in` behaviors instead of `&kp LG(...)`
- `dts/cg_toggle.dtsi` — adds the two zoom behavior nodes

- `zephyr/module.yml` — adds `cmake`, `kconfig` and `dts_root`; keeps `board_root`
- `config/west.yml` — pins the verified upstream dependency commits; documents ZMK_EXTRA_MODULES
- `config/toucan.keymap` — keeps all fallback bindings; adds
  `&mt { quick-tap-ms = <200>; };`. Flavor and tapping term stay upstream.
- `CMakeLists.txt` — builds the Ctrl/GUI, zoom and navigation features, and on
  the central half builds `src/behavior_hold_tap_qmk.c` in place of ZMK's
  `app/src/behaviors/behavior_hold_tap.c`. The upstream checkout is clean.
- `src/behavior_hold_tap_qmk.c` — ZMK v0.3.0 `behavior_hold_tap.c` plus a
  release-based `quick-tap-ms` (edits marked `Toucan2:`). `CMakeLists.txt`
  records the SHA-256 of the upstream file it was derived from and stops the
  build if that file changes. When the ZMK pin moves, re-apply the edits to the
  new upstream file and update the hash; `ZMK_APP=... scripts/test-hold-tap.sh`
  fails if the copy and upstream diverge in ordinary tap/hold resolution.

## Unchanged (byte-identical to upstream)

- `config/toucan.json`
- `boards/shields/toucan/**` except the pinch mapping above; `boards/shields/nice_view_gem/**`
- `build.yaml`, `.github/workflows/build.yml`

## Non-functional additions

- `README.md` (project readme for this fork)
- `docs/**` (design, install, Studio, verification, research, ADR)
- `tests/host/**`, `tests/hold-tap/**` (automated host tests of the real C code)
- `scripts/**` (build, host tests, static build verification, workspace setup)
- `dist/**` (prebuilt UF2s and identification files)

Regenerate the functional diff with:

```sh
diff -ruN --exclude .git --exclude docs --exclude dist --exclude tests --exclude scripts --exclude README.md \
  <upstream> <this repository>
```

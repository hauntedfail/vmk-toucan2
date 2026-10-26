# Changes relative to upstream

Upstream base: beekeeb/zmk-keyboard-toucan2 commit `6882c95bec5be89988e90feb621f78a7511e9ed7`

## Added files (functional)

- `CMakeLists.txt`
- `Kconfig`
- `src/cg_toggle.c`
- `src/cg_toggle.h`
- `src/cg_toggle_report.c`
- `dts/cg_toggle.dtsi`
- `dts/bindings/behaviors/zmk,behavior-cg-toggle.yaml`
- `config/toucan_left.overlay`
- `config/toucan_right.overlay`

## Modified files (functional)

- `zephyr/module.yml` — adds `cmake`, `kconfig` and `dts_root`; keeps `board_root`
- `config/west.yml` — pins the verified upstream dependency commits; documents ZMK_EXTRA_MODULES

## Unchanged (byte-identical to upstream)

- `config/toucan.keymap`, `config/toucan.json`
- `boards/shields/toucan/**`, `boards/shields/nice_view_gem/**`
- `build.yaml`, `.github/workflows/build.yml`

## Non-functional additions

- `README.md` (project readme for this fork)
- `docs/**` (design, install, Studio, verification, research, ADR)
- `tests/host/**` (automated host unit tests)
- `scripts/**` (build, host tests, static build verification, workspace setup)
- `dist/**` (prebuilt UF2s and identification files)

Regenerate the functional diff with:

```sh
diff -ruN --exclude .git --exclude docs --exclude dist --exclude tests --exclude scripts --exclude README.md \
  <upstream> <this repository>
```

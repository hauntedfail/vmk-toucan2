# Prebuilt firmware

These files were built from the source in this repository with the pinned
toolchain and dependencies listed in [../docs/VERIFICATION.md](../docs/VERIFICATION.md).
The left image adds the release-based Mod-Tap quick tap (tap, release, press
again and hold repeats the tap key) to the other custom features. Host tests,
build and static checks pass. It has not been accepted on the keyboard yet; see
[../docs/INSTALL.md](../docs/INSTALL.md#6-hardware-smoke-test-after-flashing).
The right image is byte-identical to the previous one.

| File | Half / role | Size (bytes) | SHA-256 |
| --- | --- | --- | --- |
| `toucan_left_zg_studio.uf2` | left half: central, display, trackpad, ZMK Studio over USB | 688 128 | `44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116` |
| `toucan_right.uf2` | right half: peripheral, trackpad | 388 608 | `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a` |

The `.sha256` files can be checked with
`shasum -a 256 -c <file>.sha256` (or `sha256sum -c`). The hashes of the
unstripped ELF build outputs are recorded in
[../docs/verification/quick-tap/elf-sha256.txt](../docs/verification/quick-tap/elf-sha256.txt) for
traceability; the ELF files themselves are not shipped.

## Identification data

| | Left | Right |
| --- | --- | --- |
| UF2 family ID | `0xADA52840` (nRF52840) | `0xADA52840` (nRF52840) |
| Flash start | `0x00027000` (application partition) | `0x00027000` |
| Flash end of image | `0x0007B000` | `0x00056700` |
| Application partition | `0x00027000` + `0xC5000` | same |
| Settings/storage partition | starts at `0x000EC000` — not touched by the image | same |
| Build target | `seeeduino_xiao_ble`, shield `toucan_left rgbled_adapter nice_view_gem`, snippet `studio-rpc-usb-uart`, `CONFIG_ZMK_STUDIO=y` | `seeeduino_xiao_ble`, shield `toucan_right rgbled_adapter` |
| ZMK | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` (v0.3.0) | same |
| Zephyr | `dacab4875df72109b96cc8977547a0dc04875bcd` (`v3.5.0+zmk-fixes`) | same |
| Zephyr SDK | 0.16.8 `macos-aarch64` | same |
| ZMK Studio behavior name | "Toggle Ctrl GUI" (also "Ctrl GUI Swap On"/"Ctrl GUI Swap Off") | not applicable (no Studio on the peripheral) |
| Mod-Tap | `mod_tap`, hold-preferred, tapping term 200 ms, `quick-tap-ms` 200 measured from release (`src/behavior_hold_tap_qmk.c`) | resolved on central; peripheral image unchanged |
| Startup settings reset | `CONFIG_ZMK_SETTINGS_RESET_ON_START` disabled | disabled |

`*.uf2.info` contains the machine-readable version of the identification data.

## Flashing

Do not flash `settings_reset`. See
[../docs/INSTALL.md](../docs/INSTALL.md) for the full procedure and
[../docs/STUDIO.md](../docs/STUDIO.md) for assigning the behavior.

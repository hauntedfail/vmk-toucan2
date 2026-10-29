# Prebuilt firmware

These files were built from the source in this repository with the pinned
toolchain and dependencies listed in [../docs/VERIFICATION.md](../docs/VERIFICATION.md).
No physical Toucan2 was available for a hardware test; see the checklist in
[../docs/INSTALL.md](../docs/INSTALL.md#6-hardware-smoke-test-after-flashing).

| File | Half / role | Size (bytes) | SHA-256 |
| --- | --- | --- | --- |
| `toucan_left_zg_studio.uf2` | left half: central, display, trackpad, ZMK Studio over USB | 687 616 | `aca645d40508d1c18a2b995f82ce9681fe299b82afaefbb62e500e1cd9b93033` |
| `toucan_right.uf2` | right half: peripheral, trackpad | 388 608 | `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a` |

The `.sha256` files can be checked with
`shasum -a 256 -c <file>.sha256` (or `sha256sum -c`). The hashes of the
unstripped ELF build outputs are recorded in
[../docs/verification/elf-sha256.txt](../docs/verification/elf-sha256.txt) for
traceability; the ELF files themselves are not shipped.

## Identification data

| | Left | Right |
| --- | --- | --- |
| UF2 family ID | `0xADA52840` (nRF52840) | `0xADA52840` (nRF52840) |
| Flash start | `0x00027000` (application partition) | `0x00027000` |
| Flash end of image | `0x0007AF00` | `0x00056700` |
| Application partition | `0x00027000` + `0xC5000` | same |
| Settings/storage partition | starts at `0x000EC000` — not touched by the image | same |
| Build target | `seeeduino_xiao_ble`, shield `toucan_left rgbled_adapter nice_view_gem`, snippet `studio-rpc-usb-uart`, `CONFIG_ZMK_STUDIO=y` | `seeeduino_xiao_ble`, shield `toucan_right rgbled_adapter` |
| ZMK | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` (v0.3.0) | same |
| Zephyr | `dacab4875df72109b96cc8977547a0dc04875bcd` (`v3.5.0+zmk-fixes`) | same |
| Zephyr SDK | 0.16.8 `macos-aarch64` | same |
| ZMK Studio behavior name | "Toggle Ctrl GUI" (also "Ctrl GUI Swap On"/"Ctrl GUI Swap Off") | not applicable (no Studio on the peripheral) |
| Mod-Tap quick tap | `quick-tap-ms = <250>` on `&mt` (`config/toucan.keymap`) | same |

`*.uf2.info` contains the machine-readable version of the identification data.

## Flashing

Do not flash `settings_reset`. See
[../docs/INSTALL.md](../docs/INSTALL.md) for the full procedure and
[../docs/STUDIO.md](../docs/STUDIO.md) for assigning the behavior.

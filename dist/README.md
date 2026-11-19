# Prebuilt firmware

These files were built from the source in this repository with the pinned
toolchain and dependencies listed in [../docs/VERIFICATION.md](../docs/VERIFICATION.md).
This is version 1.10.0 (see [../CHANGELOG.md](../CHANGELOG.md)). The right image
sends trackpad events to the left half from a thread of their own, which
removes a hang of the right half during trackpad use; it is the first right
image that differs from the earlier builds and has not been flashed yet. The
left image is that of 1.9.0: it
recognises the trackpad's two-finger double tap (smart zoom on macOS), keeps
the Ctrl/GUI swap state per connected device (USB and each Bluetooth
profile), sends the correct pinch zoom chord, and contains the release-based
Mod-Tap quick tap of 1.6.0. Host
tests, build and static checks pass. It has not been accepted on the keyboard
yet; see
[../docs/INSTALL.md](../docs/INSTALL.md#6-hardware-smoke-test-after-flashing).

| File | Half / role | Size (bytes) | SHA-256 |
| --- | --- | --- | --- |
| `toucan_left_zg_studio.uf2` | left half: central, display, trackpad, ZMK Studio over USB | 690 176 | `7d6cd18a52c46d2a0ead17d26443776f910626225b2a11f14ca51a9f8ace4773` |
| `toucan_right.uf2` | right half: peripheral, trackpad | 390 144 | `378c319540d48c20749d157044143f383e9e4d4cfbb118d58f27f899f395ed96` |

The `.sha256` files can be checked with
`shasum -a 256 -c <file>.sha256` (or `sha256sum -c`). The hashes of the
unstripped ELF build outputs are recorded in
[../docs/verification/split-input-relay/elf-sha256.txt](../docs/verification/split-input-relay/elf-sha256.txt) for
traceability; the ELF files themselves are not shipped.

## Identification data

| | Left | Right |
| --- | --- | --- |
| UF2 family ID | `0xADA52840` (nRF52840) | `0xADA52840` (nRF52840) |
| Flash start | `0x00027000` (application partition) | `0x00027000` |
| Flash end of image | `0x0007B400` | `0x00056A00` |
| Application partition | `0x00027000` + `0xC5000` | same |
| Settings/storage partition | starts at `0x000EC000` — not touched by the image | same |
| Build target | `seeeduino_xiao_ble`, shield `toucan_left rgbled_adapter nice_view_gem`, snippet `studio-rpc-usb-uart`, `CONFIG_ZMK_STUDIO=y` | `seeeduino_xiao_ble`, shield `toucan_right rgbled_adapter` |
| ZMK | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` (v0.3.0) | same |
| Zephyr | `dacab4875df72109b96cc8977547a0dc04875bcd` (`v3.5.0+zmk-fixes`) | same |
| Zephyr SDK | 0.16.8 `macos-aarch64` | same |
| ZMK Studio behavior name | "Toggle Ctrl GUI" (also "Ctrl GUI Swap On"/"Ctrl GUI Swap Off") | not applicable (no Studio on the peripheral) |
| Mod-Tap | `mod_tap`, hold-preferred, tapping term 200 ms, `quick-tap-ms` 200 measured from release (`src/behavior_hold_tap_qmk.c`) | resolved on central; peripheral image unchanged |
| Ctrl/GUI swap state | one per endpoint (USB + BLE profiles 0 to 4), settings key `cg_toggle/endpoints` | not kept on the peripheral |
| Trackpad events | processed here (input listener, double tap) | queued and sent by their own thread (`src/split_input_relay.c`, queue of 32) |
| Startup settings reset | `CONFIG_ZMK_SETTINGS_RESET_ON_START` disabled | disabled |

`*.uf2.info` contains the machine-readable version of the identification data.

## Flashing

Do not flash `settings_reset`. See
[../docs/INSTALL.md](../docs/INSTALL.md) for the full procedure and
[../docs/STUDIO.md](../docs/STUDIO.md) for assigning the behavior.

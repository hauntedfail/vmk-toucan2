# Toucan2 firmware with "Toggle Ctrl GUI"

This repository is a ZMK v0.3 configuration/module for the
[beekeeb Toucan2](https://github.com/beekeeb/zmk-keyboard-toucan2) split
keyboard, extended with a "Toggle Ctrl GUI" feature equivalent to QMK's
`CG_TOGG` / BMP's `CG_TOGG`, and with a QMK-style quick tap for Mod-Tap keys
(see "Mod-Tap quick tap" below).

It is based on the upstream `beekeeb/zmk-keyboard-toucan2` repository at the
state that pins ZMK v0.3. The keymap bindings, both shields, the trackpad
support, the display, the RGB LED widget, BLE/USB and ZMK Studio support are
kept exactly as upstream; the changes are additive apart from one devicetree
property on `&mt` (see "Mod-Tap quick tap" below).

## What the feature does

One key press switches the Ctrl/GUI exchange on or off:

* when **off** (the default), the keyboard behaves exactly like stock firmware,
* when **on**, the host receives the left/right modifier bits exchanged:

  | physical key | reported to the host |
  | --- | --- |
  | Left Ctrl | Left GUI (Command / Win) |
  | Right Ctrl | Right GUI |
  | Left GUI | Left Ctrl |
  | Right GUI | Right Ctrl |

Shift, Alt, normal keys, consumer/media keys and mouse/trackpad actions are not
changed. The exchange is applied to the final HID keyboard report, so it does
not matter how a modifier is produced: `&kp`, a Mod-Tap hold, a sticky key, a
macro, a combo, `&kt`, key repeat, an embedded modifier such as `LC(C)` /
`LG(C)`, or an `&kp` binding inside a trackpad input processor.

The state is stored with the ZMK settings subsystem and survives a reboot,
power cycle and deep sleep. The first boot after `settings_reset` (or on a
factory-fresh board) has the exchange off.

## Trackpad pinch: standard zoom, with an optional host app

Each pinch step sends two things: an F20 marker, then the browser's standard
zoom chord (Command+= / Command+- on macOS, Ctrl+= / Ctrl+- on Windows; the
Ctrl/GUI swap turns Ctrl into Command while it is on).

If no companion app is running, the F20 marker has no effect and the browser
does its normal page zoom. That is the fallback, and it is what the keyboard
does out of the box.

If a companion app is running, it consumes the marker, suppresses the
following chord and performs an app-specific action instead. The app is
optional and is not implemented in this repository; the design, protocol and
per-OS feasibility (including the macOS limitation that the real "smart zoom"
gesture cannot be synthesized through public APIs) are in
[docs/HOST-APP.md](docs/HOST-APP.md).

Browser back/forward works without any app. `&cg_back` and `&cg_forward`
send Command+[ / Command+] in macOS mode and Alt+Left / Alt+Right in Windows
mode, all from the firmware; the host only sees the Toucan2 HID device.


## ZMK Studio

The behavior is available in ZMK Studio as a zero-argument behavior named
**Toggle Ctrl GUI**. Two additional helper behaviors are provided:

| behavior label | display name in ZMK Studio | effect per press |
| --- | --- | --- |
| `&cg_toggle` | Toggle Ctrl GUI | flip the exchange on/off |
| `&cg_toggle_on` | Ctrl GUI Swap On | turn the exchange on |
| `&cg_toggle_off` | Ctrl GUI Swap Off | turn the exchange off |

The behaviors are part of the devicetree even when the built-in keymap does not
use them, so they can be assigned to any key from ZMK Studio. The built-in
keymap is not modified, and adding the behaviors does not change the identity
of existing behaviors, so a keymap that is already stored on the keyboard by
ZMK Studio keeps working.

See [docs/STUDIO.md](docs/STUDIO.md) for the exact steps.

## Mod-Tap quick tap

ZMK leaves the hold-tap "quick tap" window disabled by default
(`quick-tap-ms` = -1 on `&mt`), so tapping a Mod-Tap key and then pressing it
again resolves to the hold. QMK enables it by default (`QUICK_TAP_TERM` =
`TAPPING_TERM`). This firmware enables it to match: `config/toucan.keymap`
sets `quick-tap-ms = <250>` on `&mt`.

Effect on a key that taps Backspace and holds Command:

| input | result |
| --- | --- |
| tap | one Backspace |
| tap, then press again within 250 ms and hold | Backspace repeated by the host auto-repeat (deletes continuously) |
| press and hold with no recent tap | Command held |

ZMK measures the window from press to press, QMK from release to press, hence
250 ms rather than QMK's 200 ms default. The value is an ordinary devicetree
property: change it in `config/toucan.keymap` and rebuild if the window feels
too long or too short. It is a property of the built-in `&mt` behavior, not a
keymap binding, so it also applies to a Mod-Tap key assigned from ZMK Studio.

## Repository layout

```
config/                    ZMK config directory (west.yml, keymap, overlays, conf)
  toucan_left.overlay      includes the new behavior nodes (central half)
  toucan_right.overlay     includes the new behavior nodes (peripheral half)
  toucan.keymap            upstream keymap + the &mt quick-tap property (fallback layout only)
boards/shields/            Toucan2 shields, display shield (unmodified upstream)
src/                       the module implementation
  cg_toggle.c              toggle behavior, persistence, deep-sleep flush
  cg_toggle_report.c       HID report wrapper (the actual exchange)
  cg_zoom.c                pinch zoom behavior (F20 marker + standard chord)
  cg_toggle.h              modifier exchange and state helper functions
dts/                       behavior DT binding and cg_toggle.dtsi
Kconfig, CMakeLists.txt,   module build files (the repository root is a ZMK
zephyr/module.yml          module, discovered via ZMK_EXTRA_MODULES)
tests/host/                host unit tests (no Zephyr required)
scripts/                   build and test scripts
docs/                      design, install, Studio and verification documents
dist/                      prebuilt UF2 files and checksums
```

## Prebuilt firmware

`dist/` contains the verified build of both halves:

| file | half | SHA-256 |
| --- | --- | --- |
| `toucan_left_zg_studio.uf2` | left (central, display, trackpad, ZMK Studio) | `aca645d40508d1c18a2b995f82ce9681fe299b82afaefbb62e500e1cd9b93033` |
| `toucan_right.uf2` | right (peripheral, trackpad) | `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a` |

See [docs/VERIFICATION.md](docs/VERIFICATION.md) for the exact versions,
identification data and the verification that was performed (and what was not:
no physical keyboard was available, so the final hardware-in-the-loop check is
left to the user with the procedure in [docs/INSTALL.md](docs/INSTALL.md)).

## Building

The short version, assuming a ZMK v0.3 west workspace and a working Zephyr
toolchain:

```sh
ZMK_APP=/path/to/zmk-workspace/app scripts/build.sh
```

The full setup procedure (including a from-scratch macOS setup with the exact
toolchain versions that were used) is in [docs/INSTALL.md](docs/INSTALL.md).

Run the host unit tests with:

```sh
scripts/test-host.sh
```

## Updating settings

Firmware updates preserve the settings partition. **Do not** flash
`settings_reset` and do not use "Restore Stock Settings" to install this
firmware: both would wipe the ZMK Studio keymap and the BLE pairing data. The
stored Studio keymap uses behavior local IDs keyed by behaviour names, and this
firmware only *adds* behaviors, so existing IDs are not renumbered.

## Licensing

MIT, following the upstream `beekeeb/zmk-keyboard-toucan2` repository. See
[LICENSE](LICENSE). The display font is covered by the licence in
[QuinqueFive_License.txt](QuinqueFive_License.txt).

The feature was designed after evaluating (and not shipping)
[`kot149/zmk-layout-shift`](https://github.com/kot149/zmk-layout-shift); the
evaluation is recorded in [docs/research/layout-shift-compat.md](docs/research/layout-shift-compat.md).

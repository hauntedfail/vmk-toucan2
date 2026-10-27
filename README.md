# Toucan2 firmware with "Toggle Ctrl GUI"

This repository is a ZMK v0.3 configuration/module for the
[beekeeb Toucan2](https://github.com/beekeeb/zmk-keyboard-toucan2) split
keyboard, extended with a "Toggle Ctrl GUI" feature equivalent to QMK's
`CG_TOGG` / BMP's `CG_TOGG`.

It is based on the upstream `beekeeb/zmk-keyboard-toucan2` repository at the
state that pins ZMK v0.3. The keymap, both shields, the trackpad support, the
display, the RGB LED widget, BLE/USB and ZMK Studio support are kept exactly as
upstream; the feature is additive.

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

## Trackpad pinch -> view-only OS zoom

The Toucan2 right-half trackpad's pinch gesture no longer sends the browser
page-zoom shortcuts. It now sends the operating system's view-only zoom
shortcut, selected by the same Ctrl/GUI mode:

| mode | pinch out | pinch in |
| --- | --- | --- |
| Ctrl/GUI swap ON (macOS mode) | Option+Command+- (Accessibility zoom out) | Option+Command+= (Accessibility zoom in) |
| Ctrl/GUI swap OFF (Windows mode) | Win+Numpad - (Magnifier zoom out) | Win+Numpad + (Magnifier zoom in) |

The page is not re-laid out; the screen is magnified. macOS needs
Accessibility -> Zoom -> "Use keyboard shortcuts to zoom" enabled. Windows
opens its built-in Magnifier automatically.

The gesture is still the trackpad's pinch; ZMK cannot emit an Apple-style
multitouch "smart zoom" gesture. See [docs/DESIGN.md](docs/DESIGN.md#trackpad-pinch-view-only-os-zoom)
for the details.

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

## Repository layout

```
config/                    ZMK config directory (west.yml, keymap, overlays, conf)
  toucan_left.overlay      includes the new behavior nodes (central half)
  toucan_right.overlay     includes the new behavior nodes (peripheral half)
  toucan.keymap            unmodified upstream keymap (fallback layout only)
boards/shields/            Toucan2 shields, display shield (unmodified upstream)
src/                       the module implementation
  cg_toggle.c              toggle behavior, persistence, deep-sleep flush
  cg_toggle_report.c       HID report wrapper (the actual exchange)
  cg_zoom.c                OS-aware pinch zoom behavior for the trackpad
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
| `toucan_left_zg_studio.uf2` | left (central, display, trackpad, ZMK Studio) | `1da1c0fb56669b17d6c6bef133beef1f897ab5c181d713ea1a631aa9d58e077c` |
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

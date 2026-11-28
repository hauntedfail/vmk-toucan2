# VMK Toucan 2 Firmware (`vmk-toucan2`)

Custom ZMK v0.3 firmware module and configuration for the
[beekeeb Toucan2](https://github.com/beekeeb/zmk-keyboard-toucan2) split
keyboard, designed to pair with [VMK Studio](https://github.com/hauntedfail/vmk_studio).
Includes per-endpoint "Toggle Ctrl GUI" (`CG_TOGG`), QMK-style release-based
Mod-Tap quick-tap, OS-aware trackpad pinch/smart-zoom/3-finger swipes, eager
debounce, 125 Hz TPS43 active polling, zero-delta split relay filtering,
peripheral disconnect input release guard, hardware watchdog recovery, and
`nice_view_gem` BLE/CG status display.

It is based on the upstream `beekeeb/zmk-keyboard-toucan2` repository at the
state that pins ZMK v0.3. The keymap bindings, both shields, the trackpad
support, the display, the RGB LED widget, BLE/USB and ZMK Studio support are
retained. The existing OS-aware trackpad pinch mapping is retained; no key
binding is changed or reset by the Mod-Tap quick tap.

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

The state is kept **per connected device**: USB and each Bluetooth profile
have their own. Selecting another Bluetooth profile brings that host's state
with it, so a Mac on profile 0 can have the exchange on and a Windows PC on
profile 1 can have it off without pressing the toggle key after every switch.
The toggle key changes the state of the device the keyboard is sending to at
that moment.

The states are stored with the ZMK settings subsystem and survive a reboot,
power cycle and deep sleep. The first boot after `settings_reset` (or on a
factory-fresh board) has the exchange off everywhere. A keyboard updated from
a version with one state for the whole keyboard starts with that state on
every device; turn it off once on the hosts that should not have it.

## Trackpad pinch: standard zoom, or the macOS pinch gesture with the helper

Each pinch step sends two things: an F20 marker, then the browser's standard
zoom chord (Command+= / Command+- on macOS, Ctrl+= / Ctrl+- on Windows; the
Ctrl/GUI swap turns Ctrl into Command while it is on).

If no companion app is running, the F20 marker has no effect and the browser
does its normal page zoom. That is the fallback, and it is what the keyboard
does out of the box.

If a companion app is running, it consumes the marker, suppresses the
following chord and performs its own action instead. For macOS that app is
**Toucan 2 Helper** ([host/macos](host/macos/README.md)): it turns the pinch
into the magnify gesture of an Apple trackpad, so the view zooms under the
pointer and the page size does not change. It works over USB and Bluetooth
alike and needs no firmware change. The protocol and why the gesture cannot
come from the keyboard alone are in [docs/HOST-APP.md](docs/HOST-APP.md).

### Smart zoom

Two-finger double tap on the trackpad is macOS smart zoom: the application
zooms to the content under the pointer, and back on the next double tap. The
firmware recognises the double tap (`src/input_processor_double_tap.c`) and
sends an F19 marker; Toucan 2 Helper turns it into the system's smart magnify
event. This is active on endpoints whose Ctrl/GUI swap is on. There, a single
two-finger tap is still the right click, 250 ms later than before, because
the keyboard has to wait for a possible second tap; macOS does the same on
its own trackpads. On other endpoints the tap is an immediate right click.
"Smart Zoom" can also be put on a key in ZMK Studio.

### Trackpad events from the right half

The right half sends trackpad events to the left half from a thread of their
own (`src/split_input_relay.c`). With stock ZMK v0.3.0 the right half could
hang when the link between the halves was slow during a gesture: the touch
layer stayed on and the half had to be power-cycled. The cause and the fix
are in [CHANGELOG.md](CHANGELOG.md) (1.10.0) and
[docs/DESIGN.md](docs/DESIGN.md#trackpad-events-from-the-peripheral-half).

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

A Mod-Tap key (for example hold GUI / tap Backspace) behaves like this:

| Input | Result |
| --- | --- |
| short tap | the tap key once |
| press and hold | the modifier, after 200 ms or as soon as another key is pressed |
| tap, release, press again within 200 ms and keep holding | the tap key stays down; the host auto-repeats it until the key is released |
| tap, release, wait 200 ms or longer, press and hold | the modifier |
| tap, press any other key, press and hold | the modifier |

The third row is QMK's `QUICK_TAP_TERM` (default 200 ms), which is what a QMK
board such as the wings42 does. The 200 ms are counted **from the release of
the tap to the next press**, as in QMK. Stock ZMK has `quick-tap-ms` too, but
counts from the first press, so the usable gap shrinks with a slower tap.

Details:

* The first tap has to be a real tap: shorter than the tapping term and with
  no other key pressed while it was down. A press that became the modifier
  does not start a repeat.
* Short presses chain (tap, tap, tap, hold). After a repeat that was held for
  200 ms or longer, the next press is resolved normally again.
* The tap/hold decision itself is the upstream one, unchanged: `hold-preferred`
  with a 200 ms tapping term. Layer-Tap is not affected. To give Layer-Tap the
  same repeat, add `&lt { quick-tap-ms = <200>; };` to `config/toucan.keymap`.
* The window is `quick-tap-ms` in `config/toucan.keymap`. It is a property of
  the behavior, so keys assigned in ZMK Studio use it without reassignment.
  No Studio binding, setting or pairing is changed.

Implementation: `src/behavior_hold_tap_qmk.c` is ZMK v0.3.0's
`behavior_hold_tap.c` with the release-based comparison added (about 80 lines,
each marked `Toucan2:`). `CMakeLists.txt` builds it in place of the upstream
file on the central half, so there is still one resolver for Mod-Tap and
Layer-Tap and the ZMK checkout stays unpatched. `scripts/test-hold-tap.sh`
runs the real C file on a mocked platform and, with `ZMK_APP` set, checks that
with quick tap disabled it emits exactly what upstream emits.

An earlier attempt at this (2026-11-05) also switched Mod-Tap to
`tap-preferred` and was rejected on the keyboard. This version does not change
the flavor or any timing of ordinary taps and holds.

## Repository layout

```
config/                    ZMK config directory (west.yml, keymap, overlays, conf)
  toucan_left.overlay      includes the new behavior nodes (central half)
  toucan_right.overlay     includes the new behavior nodes (peripheral half)
  toucan.keymap            upstream bindings (fallback only); Mod-Tap quick-tap-ms
boards/shields/            Toucan2 shields, display shield (unmodified upstream)
src/                       the module implementation
  cg_toggle.c              toggle behavior, persistence, deep-sleep flush
  cg_toggle_report.c       HID report wrapper (the actual exchange)
  cg_zoom.c                pinch zoom behavior (F20 marker + standard chord), smart zoom marker
  input_processor_double_tap.c  two-finger tap vs double tap on the trackpad
  cg_toggle.h              modifier exchange and state helper functions
  behavior_hold_tap_qmk.c  ZMK hold-tap resolver + release-based quick tap
  split_input_relay.c      right half: trackpad events sent from their own thread
  split_input_queue.c/.h   the non-blocking queue behind it (merges motion)
dts/                       behavior DT binding and cg_toggle.dtsi
Kconfig, CMakeLists.txt,   module build files (the repository root is a ZMK
zephyr/module.yml          module, discovered via ZMK_EXTRA_MODULES)
host/macos/                Toucan 2 Helper: macOS helper for the pinch gesture
tests/host/                host unit tests (no Zephyr required)
tests/hold-tap/            host tests of the hold-tap resolver (real C)
tests/split-input/         host tests of the trackpad event queue and relay
tests/manual/              key-hold-check.html: what the host receives
scripts/                   build and test scripts
docs/                      design, install, Studio and verification documents
dist/                      prebuilt UF2 files and checksums
```

## Prebuilt firmware

`dist/` contains the verified build of both halves:

| file | half | SHA-256 |
| --- | --- | --- |
| `toucan_left_zg_studio.uf2` | left (central, display, trackpad, ZMK Studio) | `2811a795b85b040cfef289acf7b826adafd7fde4af5e4e7c9c4845faf54716da` |
| `toucan_right.uf2` | right (peripheral, trackpad) | `9d3ef56a0ac40c37aadecbbd855218c2ad7399f87c7d58bcfa268b864249407a` |

This is version 1.11.0; the history is in [CHANGELOG.md](CHANGELOG.md).

See [docs/VERIFICATION.md](docs/VERIFICATION.md) for the exact versions,
identification data and the verification performed. The per-device Ctrl/GUI
state (1.7.0), the pinch zoom fix (1.7.1), smart zoom (1.9.0) and the Mod-Tap
quick tap (1.6.0) have not been accepted on the keyboard yet, and the right
image of 1.10.0 has not been flashed yet; use the procedure in
[docs/INSTALL.md](docs/INSTALL.md).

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

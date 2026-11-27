# Design: Ctrl/GUI exchange at the HID report boundary

## Goal

Provide a "Toggle Ctrl GUI" key equivalent to QMK's `CG_TOGG` (BMP's
`QK_MAGIC_TOGGLE_CTL_GUI`):

* one press toggles the exchange, the release does nothing,
* when on, Left Ctrl is reported as Left GUI and Right Ctrl as Right GUI, and
  the GUI keys are reported as Ctrl (the exchange is symmetric),
* Shift, Alt, normal keys, media keys and mouse/trackpad actions are not
  affected,
* the exchange is independent of layers and of how a keycode was produced,
* the state is persistent, defaults to off, and is selectable in ZMK Studio as
  a zero-argument behavior named "Toggle Ctrl GUI",
* existing Studio keymaps, pairings and settings are preserved.

## Where to apply the exchange

ZMK v0.3 routes a key press through three stages:

1. **Keymap/behavior stage:** a binding (`&kp`, `&mt`, `&sk`, `&kt`, macro,
   combo, input processor, …) eventually calls
   `raise_zmk_keycode_state_changed()` with an encoded keycode. That event
   carries the key usage plus explicit/implicit modifier bits.
2. **HID listener stage:** `src/hid_listener.c` translates the event into
   `zmk_hid_press()`/`zmk_hid_release()`, `zmk_hid_register_mods()` and
   `zmk_hid_implicit_modifiers_press()`. The logical HID state (including a
   reference count per explicit modifier) is updated here.
3. **Report stage:** when a report must be sent, the endpoint code reads
   `zmk_hid_get_keyboard_report()` (BLE notify, USB interrupt IN, USB
   `GET_REPORT`) or `zmk_hid_get_boot_report()` (USB boot protocol) and sends
   the bytes.

The exchange is implemented at **stage 3**, by wrapping those two getters
(`src/cg_toggle_report.c`, link option `-Wl,--wrap=…`). When the feature is
enabled the wrapper returns a copy of the report in which
`body.modifiers` has the Ctrl/GUI bits exchanged; when it is disabled the
untouched real report pointer is returned, so behaviour is bit-for-bit the
same as stock firmware.

This choice has several consequences that are the reason for it:

* **Complete coverage with no per-behavior work.** Every path that can set a
  Ctrl/GUI bit ends up in the same modifier byte. Explicit modifiers (plain
  modifier keys, Mod-Tap hold modifiers, sticky-key modifiers), implicit
  modifiers (`LC(A)`, `LG(C)`), consumer-page keys with modifiers, macros,
  combos, key toggles, key repeat and `&kp` bindings inside trackpad input
  processors are all covered. There is no list of behaviors to keep in sync.
* **No press/release bookkeeping of our own.** The wrapper never changes
  ZMK's logical state. A release always updates the same logical bit its press
  created, so toggling while keys are held cannot lose a release, duplicate a
  press or leave a modifier stuck.
* **Layer independence.** Layers only choose which binding runs; the
  exchanged bits are applied after the binding has produced its keycode.
* **Minimal blast radius.** The keymap, the behaviors and the HID state
  machine are untouched. The wrapper is a pure function of the current report
  and one boolean.

### Definition of "toggle while holding"

The state takes effect for every report that is generated from the moment the
toggle press is handled:

* the logical HID state is not modified by the toggle;
* the toggle handler sends a fresh keyboard report so the host immediately
  sees the new mapping of the currently held modifiers;
* releases after the toggle update the same logical bits as before, so the
  host sees the corresponding exchanged bits go up and down. Nothing is
  rewritten retroactively.

Example: hold Left Ctrl (host sees Left GUI while the exchange is on) → toggle
off → the new report shows Left Ctrl down and Left GUI up in the same report →
release Left Ctrl → Left Ctrl up. No modifier is left pressed.

## Left/right and the exact bit mapping

Only these four bits of the keyboard report modifier byte are exchanged:

| bit | name | becomes |
| --- | --- | --- |
| `0x01` | Left Ctrl | `0x08` Left GUI |
| `0x08` | Left GUI | `0x01` Left Ctrl |
| `0x10` | Right Ctrl | `0x80` Right GUI |
| `0x80` | Right GUI | `0x10` Right Ctrl |

`0x02`/`0x20` (Shift) and `0x04`/`0x40` (Alt) are passed through unchanged,
as are all other bits. The function is an involution (applying it twice is the
identity) and has no other side effects; this is unit-tested exhaustively over
all 256 modifier values (`tests/host/test_cg_toggle.c`).

The mouse report carries buttons and movement only, so pointing actions are
not affected. Consumer-page reports carry no modifier bits; embedded modifiers
of a consumer keycode are exchanged in the keyboard report that accompanies
them.

## Persistence

* State: one bit per endpoint (USB, then each BLE profile, numbered by
  `zmk_endpoint_instance_to_index()`), default off, stored as the 32 bit field
  `cg_toggle/endpoints` in the settings partition through
  `settings_save_one()`. Only the central half keeps it; the peripheral half
  never builds a report and its code is unchanged.
* Lookup: `cg_toggle_is_enabled()` reads the bit of
  `zmk_endpoints_selected()` each time a report is built. There is no listener
  to keep in step with the endpoint, so the mapping cannot lag behind a switch.
  ZMK clears the report on the old endpoint before it selects the new one.
* Upgrade: firmware up to 1.6.0 stored one boolean, `cg_toggle/enabled`. Until
  `cg_toggle/endpoints` exists, every endpoint reads that boolean, so an update
  changes nothing by itself. The first toggle writes the new key (all
  endpoints at the old value, except the one that was toggled). The old key is
  left in place; an older firmware flashed later still finds it.
* Load: a static settings handler fills both values during ZMK's
  `settings_load()` at boot (before the keymap/storage consumers are used).
  `cg_toggle/endpoints` wins whichever key is read first.
* Save: a `k_work_delayable` debounce. Rapid toggles are coalesced into one
  flash write. The delay is `CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS`, default
  **1000 ms**. ZMK's global `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` defaults to
  60 s; using it here would lose a recent toggle when the keyboard is powered
  off or reset shortly afterwards. The value can be raised to 60000 to follow
  ZMK's global policy exactly; with the default, at most one write happens per
  toggle burst, which is negligible for flash wear.
* Deep sleep on nRF52 is a system-off state. A listener on
  `zmk_activity_state_changed` flushes a pending save synchronously when the
  keyboard enters sleep, so "toggle then immediately sleep" cannot lose the
  state.
* OS detection is out of scope: the keyboard does not know what the host is.
  The owner sets the state once per endpoint and it is remembered.
* The state belongs to the endpoint, not to the BLE profile alone. With a USB
  host attached and USB preferred, selecting another BLE profile does not move
  the output, and the USB state keeps applying.
* The state is tied to the slot, not to the host behind it. A BLE profile that
  is cleared and paired with another computer keeps the bit of the previous
  one, and every USB host shares the single USB bit. One press of the toggle
  key corrects it.
* The OS-aware behaviors (pinch zoom, browser back/forward) read the same
  state when they are pressed, so they follow the selected endpoint as well.
* Rolling back to firmware up to 1.6.0 is harmless: it ignores
  `cg_toggle/endpoints` and uses `cg_toggle/enabled` as it was before the
  update. Toggles made while the old firmware runs change only that old key,
  and are not seen after updating again, because `cg_toggle/endpoints` wins.

## Trackpad pinch: standard zoom and host-app marker

Upstream maps the trackpad's pinch gesture to `&kp LG(MINUS)` / `&kp LG(EQUAL)`
(macOS page zoom) via the `zmk-input-zoom` input processor
(`boards/shields/toucan/toucan.dtsi`, `zip_zoom_mapper`). That binding now
points at two zero-argument behaviors, `&cg_zoom_out` and `&cg_zoom_in`
(`src/cg_zoom.c`). Each pinch step emits, in order:

1. an **F20** press/release marker,
2. the standard browser zoom chord: `Ctrl+=` / `Ctrl+-`. The report-level
   Ctrl/GUI exchange turns the Ctrl bit into GUI (Command) while the swap is
   on, so the same chord becomes `Command+=` / `Command+-` on macOS.

The encoded chord is not OS-dependent; the current Ctrl/GUI mode selects the
host-visible modifier.

Without a companion app, F20 has no meaning and the standard browser zoom
works. That is the fallback: installing the firmware alone keeps a working
pinch zoom. The marker only enables an optional app to upgrade the action.

A companion app design is in [HOST-APP.md](HOST-APP.md). In short: an event
tap/hook consumes the marker, sets a short window, suppresses the following
chord and performs an app-specific action; if it cannot perform the action it
lets the chord through (fail-open). The app is not implemented or tested in
this repository.

Limitations:

* The Apple trackpad's real "smart zoom" gesture (two-finger double-tap,
  `NSEventTypeSmartMagnify`) cannot be synthesized through public APIs, so
  even a companion app cannot reproduce it; it can only invoke the foreground
  app's own zoom action.
* Windows and Linux browsers implement pinch/page zoom themselves (Ctrl+wheel
  or the zoom shortcuts), so those platforms do not need an OS-level gesture;
  a companion app there is only useful for app-specific behaviour.
* F20 is a plain keyboard usage. Without the app it is a harmless extra
  keystroke, but it is not completely invisible to the host.
* The pinch processor runs on the central half; the right half's firmware
  does not include the behavior code.

## Trackpad events from the peripheral half

In ZMK v0.3.0 the peripheral's `zmk,input-split` node registers an input
callback (`app/src/pointing/input_split.c`) that calls
`zmk_split_peripheral_report_event()`; over Bluetooth that ends in
`bt_gatt_notify()` on Zephyr's input thread. Three facts make this a
deadlock on a slow link:

* `bt_gatt_notify()` waits forever for a transmit context when it is not
  called from the system work queue (`tx_meta_data_alloc()` in Zephyr's
  `att.c`, `conn_tx_alloc()` in `conn.c`); there are three
  (`CONFIG_BT_CONN_TX_MAX`).
* Those contexts are only freed on the system work queue
  (`tx_complete_work`).
* The trackpad driver reports from the system work queue with
  `input_report(..., K_FOREVER)`; Zephyr's input queue holds 16 events.

With the three contexts in flight and the input thread waiting for a fourth,
the driver fills the input queue and blocks the system work queue; from then
on nothing frees a context. The key matrix is scanned on the same work queue.

`src/split_input_relay.c` wraps `zmk_split_peripheral_report_event()` with
the linker's `--wrap` (only the call from `input_split.c` is redirected; ZMK's
own callers are in the function's source file). Input events go into
`src/split_input_queue.c` under a spinlock and are sent by a dedicated work
queue thread at the priority of ZMK's own notification thread. The input
thread never waits, so the driver never blocks the system work queue for
long, and the sending thread may wait for the radio without consequence.

The queue (32 entries) is built for a stalled link:

* Relative events of the same device and code are added to the entry that is
  already waiting, as long as only motion is queued behind it. The central
  half adds relative values up anyway, and the zoom processor tracks
  remainders, so the result is the same travel in fewer, larger events.
* A merged event that closes a report moves the `sync` flag to the newest
  waiting motion entry, so no axis is left unflushed.
* Button and touch changes are never merged. When the queue is full, new
  motion is dropped; a button or touch change evicts the oldest waiting
  motion, or the oldest entry if there is none.

Alternatives: `CONFIG_INPUT_MODE_SYNCHRONOUS` would move the notify onto the
system work queue, where the Bluetooth host fails instead of waiting, and
touch releases would be dropped on every stall. Larger queues only make the
hang rarer. Replacing ZMK's `service.c` as the hold-tap source is replaced
would work, but copies a large file for a one-function change. ZMK queues
input events in the transport in later versions; this file goes when the pin
moves there.

A touch that starts in the base chain holds layer 4. While layer 4 is active,
`touch_release` handles the lift before the `scroller` override on layers 1
and 2. Its `process-next` keeps motion on the selected processor chain.
A touch that starts while scrolling stays on the scroller chain.

## ZMK Studio integration
## ZMK Studio integration

* Three devicetree behaviors with `compatible = "zmk,behavior-cg-toggle"`,
  `#binding-cells = <0>` and `display-name` set:
  `Toggle Ctrl GUI` (flip), `Ctrl GUI Swap On`, `Ctrl GUI Swap Off`.
* The nodes are unconditional (no `/omit-if-no-ref/`) and are instantiated by
  `BEHAVIOR_DT_INST_DEFINE()` in `src/cg_toggle.c`, so they appear in the
  Studio behavior picker even though the built-in keymap does not reference
  them. Studio builds additionally set `ZMK_BEHAVIORS_KEEP_ALL`.
* Behavior identity: Studio stores behavior *local IDs* in settings keyed by
  the behavior's device name. Device names come from the devicetree node name
  (there is deliberately **no** `label` property on the new nodes). This
  firmware only appends three new names; it does not rename or replace
  `key_press` or any other behavior, and with the default settings-table local
  ID mechanism existing IDs are loaded by name and never renumbered. This is
  why an existing Studio keymap keeps working after flashing and why no
  "Restore Stock Settings" is needed.
* `toggle-mode` (`"flip"`, `"on"`, `"off"`) is validated by the behavior
  binding YAML (`dts/bindings/behaviors/zmk,behavior-cg-toggle.yaml`).

## Build integration

The repository root is a ZMK module (`zephyr/module.yml`, `CMakeLists.txt`,
`Kconfig`), so ZMK's reusable build workflow picks it up as
`ZMK_EXTRA_MODULES` automatically. It also acts as a devicetree root
(`dts_root: .`), which is what makes `#include <cg_toggle.dtsi>` resolve from
the config overlays, and as a board root (the upstream Toucan2 shields).

The HID wrapper source and the `--wrap` flags are only compiled/added on the
central half (`!ZMK_SPLIT || ZMK_SPLIT_ROLE_CENTRAL`), matching the condition
under which ZMK compiles `src/hid.c`. The peripheral half compiles the behavior
driver and settings code (for symmetry and so a central-side swap keeps
working), but no HID report path exists there.

## Alternatives considered

### kot149/zmk-layout-shift (evaluated, not shipped)

The module was cloned and analysed at commit
`c242c13c9c5a6100b3980b8c725c734c368670de` (branch `v2`) against ZMK
`edf5c081…`. It is expected to compile on ZMK v0.3 and it does provide an
`&tog_ls` behavior used with a swap-ctrl-cmd map plus persistence. It was not
adopted because:

1. The intended zero-code configuration mechanism is to override `&kp` with
   the module's key-press behavior via
   `layout_shift_kp_override.dtsi`. That file adds
   `label = "LAYOUT_SHIFT_KEY_PRESS"` to the `kp` node. Zephyr derives the
   behavior device name from the `label` property, so `&kp`'s device name (and
   therefore its ZMK Studio local ID) changes from `key_press` to
   `LAYOUT_SHIFT_KEY_PRESS`. A previously stored Studio keymap that binds
   `&kp` would fail to resolve after the update — exactly the compatibility
   risk the requirements forbid.
2. The module's coverage is per-keycode (`&kpls`/overridden `&kp`). It does
   not transform keycodes that never pass through `&kp` (for example `&kt`
   key-toggle events and key-repeat replays), and its own test suite does not
   cover the override path.
3. It would be a new external dependency that targets ZMK `main` without
   releases, so it would have to be pinned to a commit anyway.

A minimal fork patch (remove the label, fix the driver instance handling) and a
config-only variant were also examined; both are feasible but strictly larger
and riskier than the report-level wrapper, which does not touch any existing
behavior. Details and reproduction steps:
[docs/research/layout-shift-compat.md](research/layout-shift-compat.md).

### Event-level transform (rejected)

Wrapping `raise_zmk_keycode_state_changed()` or subscribing to
`zmk_keycode_state_changed` earlier than the HID listener and rewriting the
event would also cover all keycode sources in principle. It is less robust
than the report wrapper:

* ZMK v0.3 has no listener priorities; ordering depends on link order, and the
  HID listener is not the only listener (hold-tap, sticky key, key repeat and
  caps-word also observe the event).
* Several behaviors store and re-raise keycode events (hold-tap's captured
  events, key repeat). A transforming listener would have to detect and avoid
  double-transforming those re-raised events.
* Toggling mid-press would again require per-key press/release tracking to pair
  releases with the mapping used at press time.

The report wrapper sees only the final, already-resolved keycode state, which
makes all of those problems disappear.

### Direct `zmk_hid_*` interception (rejected)

Wrapping `zmk_hid_register_mods()`, `zmk_hid_press()` and friends would
require re-implementing the press/release pairing (`register/unregister` are
separate calls for a single logical press) and still could not re-map a
modifier that is already held when the state changes. The report getter is the
narrowest choke point that has all information at once.

## Limitations and constraints

* The exchange only affects the keyboard report modifiers. It cannot change
  what a host OS does with them, and it is not an OS layout remap.
* Keys whose *keycode* embeds Ctrl/GUI are exchanged as required (e.g.
  `LC(A)` → GUI+A). The trackpad swipe gestures still use `LC(LG(...))` chords
  and follow the exchange, as before. The pinch gesture no longer uses a
  `LG(...)` chord; see "Trackpad pinch: standard zoom and host-app marker" below.
* Persistence requires `CONFIG_SETTINGS`. The delivered left firmware has it
  (ZMK Studio selects it). A non-Studio build still compiles the behavior but
  the state resets to off on boot; this is documented rather than silently
  ignored (`src/cg_toggle.c`).
* The USB **boot protocol** path (`zmk_hid_get_boot_report()`) is wrapped as
  well, but the delivered firmware has `CONFIG_ZMK_USB_BOOT=n`. If boot
  protocol support is enabled later, the wrapper will apply the exchange to
  boot reports too (it copies the report before modifying it, avoiding the
  6KRO/`.modifiers` aliasing trap in `hid.c`).
* The wrapper returns a pointer to one static copy. All current ZMK v0.3
  callers copy the bytes into their transport buffer before returning, and the
  USB `GET_REPORT`/notify callbacks are not concurrent with the endpoint send
  in practice on this single-core nRF52. This is a documented low residual
  risk, not a correctness dependency of the exchange itself.
* The feature is a compile-time module: it must be built into the firmware.
  ZMK Studio can assign it but cannot add it to a firmware that lacks it.
* Pinned to ZMK v0.3.0 / Zephyr v3.5.0+zmk-fixes. A future ZMK that stops
  reading reports through these getters would need the wrapper moved; the
  build-time verification script (`scripts/verify-build.sh`) fails if the wrap
  flags disappear from the link line.

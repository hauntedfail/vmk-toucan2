# Assigning "Toggle Ctrl GUI" in ZMK Studio

The left half of this firmware exposes the new behavior to ZMK Studio. This
document describes how to assign it and how to use it. It does not require
resetting the keyboard settings.

## Prerequisites

* The left half must run the firmware from `dist/toucan_left_zg_studio.uf2`
  (or a build with the `studio-rpc-usb-uart` snippet and
  `CONFIG_ZMK_STUDIO=y`).
* Use Chrome or Edge with <https://zmk.studio>, or the ZMK Studio desktop app.
* Connect the keyboard over USB for the most reliable connection. ZMK Studio
  over BLE is supported on Linux (web app and native apps); on macOS/Windows,
  use USB.
* If the keyboard is connected over both USB and BLE, make sure the selected
  output matches the transport used by ZMK Studio (`&out OUT_USB` or
  `&out OUT_BLE`). Otherwise the key presses go to the other host.

## Unlock the keyboard

ZMK Studio can only change the keymap when it is unlocked. Press the key that
your keymap binds to `&studio_unlock`.

On the upstream Toucan2 keymap that key is on the NAV layer, in the second
column of the third row (to the right of the left Shift position). If you have
customised the keymap in ZMK Studio, the `&studio_unlock` binding is wherever
you placed it. Select the keyboard in ZMK Studio and click "Unlock" if the UI
offers the unlock prompt for the currently selected key.

## Assign the behavior

1. Open the keymap view and select the layer and position where the toggle
   should live. Use a free key or a key you do not need; the firmware does not
   change any existing binding.
2. Open the behavior picker for that position.
3. Search for **Toggle Ctrl GUI**. The picker shows the behaviors that are
   compiled into the firmware; the three new entries are:

   | Name in ZMK Studio | Arguments | Effect |
   | --- | --- | --- |
   | Toggle Ctrl GUI | none | flips the Ctrl/GUI exchange on each press |
   | Ctrl GUI Swap On | none | turns the exchange on |
   | Ctrl GUI Swap Off | none | turns the exchange off |

4. Select **Toggle Ctrl GUI**. It has no parameters, so nothing else needs to
   be filled in.
5. Save the change (ZMK Studio's save action writes the keymap to the
   keyboard's settings partition).
6. Press the key. With the exchange off it now turns it on; the next press
   turns it off again.

The behavior is available even though the built-in `config/toucan.keymap` does
not use it. The devicetree nodes are unconditional (no `/omit-if-no-ref/`) and
the Studio build keeps all behaviors.

## Checking that it works

* Toggle the exchange on and press the left Ctrl key. A keycode viewer must
  show "Left GUI" (Command/Win) instead of "Left Ctrl". Press the left GUI key:
  it must show "Left Ctrl".
* Switch it off again: the original keys come back.
* Hold Ctrl, press the toggle key, then release Ctrl. No modifier may stay
  pressed after the release.

The state is kept per connected device: USB and each Bluetooth profile have
their own, and the toggle key changes the one the keyboard is sending to.
Selecting another Bluetooth profile switches to that host's state by itself.
The states are stored after a short debounce (about one second) and also
flushed when the keyboard goes to deep sleep. They survive reboots and power
cycles. A state belongs to the slot (USB, or Bluetooth profile 0 to 4), not to
the computer: after pairing a profile with a different computer, press the
toggle key once if that computer needs the other setting. "Browser Back",
"Browser Forward" and the pinch zoom use the same per-device state.

## Smart Zoom

"Smart Zoom" sends the marker that Toucan 2 Helper turns into macOS smart
zoom at the pointer. The trackpad's two-finger double tap already uses it; it
can also be assigned to a key. Without the helper it does nothing.

## Mod-Tap quick tap

The existing **Mod-Tap** (`mod_tap`, `&mt`) keeps its device name, compatible,
local-ID mapping and hold/tap parameter order. No Studio reassignment or reset
is needed: the quick tap is compiled into the behavior, and every key that is
assigned to Mod-Tap in Studio gets it.

Tap a Mod-Tap key, release it, press it again within 200 ms and keep holding:
the tap key stays pressed and auto-repeats. A fresh press and hold is still the
modifier (`hold-preferred`, 200 ms). Do not change a hold parameter to
compensate for the Ctrl/GUI exchange mode. Layer-Tap keeps its stock settings.
See [../README.md](../README.md#mod-tap-quick-tap).

## Notes

* The stored keymap from ZMK Studio is kept across firmware updates, and this
  firmware does not change the built-in keymap file or rename any behavior, so
  an existing Studio keymap keeps working. Do not use "Restore Stock Settings"
  for installation: it is not needed and would discard your keymap.
* The exchange is applied to the final HID report. It therefore also applies to
  modifiers produced by Mod-Taps, sticky keys, macros, combos, key toggles,
  key repeat, and to embedded modifiers such as `LC(A)`. The upstream trackpad
  gesture bindings contain GUI/Ctrl chords (`LG(MINUS)`, `LC(LG(UP))`, …); those
  chords follow the exchange while it is on, which is the intended behaviour
  for an embedded modifier and matches what QMK's `CG_TOGG` does.
* The right half has no ZMK Studio support, as upstream. Assign the key from
  the left half; the binding also works for key positions on the right half,
  because the left half is the central and processes all key positions.

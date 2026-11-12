# Host companion app design (pinch zoom)

This document describes the optional companion application for the Toucan2
trackpad pinch gesture, the protocol between the firmware and the app, and the
fallback behaviour when the app is absent.

The macOS app is implemented in [`host/macos`](../host/macos/README.md)
("Toucan 2 Helper"); Windows and Linux apps are not. This document is the design
and the acceptance criteria. The firmware side of the protocol is implemented
and built (`src/cg_zoom.c`).

## What the firmware sends

Every pinch step (the trackpad's zoom events are converted by the
`zmk-input-zoom` processor) produces two taps in this order:

1. an **F20** press/release (the marker),
2. the **standard browser zoom chord**: `Ctrl+=` / `Ctrl+-` while the Ctrl/GUI
   swap is off, or `Command+=` / `Command+-` while it is on (the report-level
   Ctrl/GUI exchange turns Ctrl into Command).

With no companion app, F20 has no standard meaning and the browser performs
its normal page zoom. That is the fallback: the behaviour a Toucan2 has
without any host software.

With the companion app running, the app consumes the F20 marker, sets a short
window (a few hundred milliseconds), and upgrades the chord that follows:

```
firmware:  F20 down, F20 up, Cmd+= down, Cmd+= up
app:       marker seen -> suppression window open
           next matching chord suppressed -> perform app-specific action
```

The app must only suppress the chord if it has successfully performed its own
action. If the action fails (no foreground app, unsupported app, permission
missing), the chord must pass through so the browser's normal zoom still
works.

## Per-OS implementation

### macOS

Implemented as "Toucan 2 Helper" (`host/macos`).

* Event source: a `CGEventTap` on keyDown/keyUp/flagsChanged at the session
  level (default tap, so the chord can be suppressed). It requires
  Accessibility permission. `NSEvent` global monitors are not enough because
  they cannot suppress events.
* Action: the pinch is posted as the **magnify gesture** an Apple trackpad
  produces (`NSEventTypeMagnify` in the receiving application), with the
  phases began / changed / ended. It goes to the window under the pointer,
  and every application that supports trackpad pinch handles it natively:
  the view zooms, the page size does not change. No per-application logic is
  needed.
* How the gesture is created: there is no public API for it. The helper
  builds a `CGEvent` of type 29 and fills the private fields that carry the
  HID event type "zoom", the magnification and the phase
  (`host/macos/Sources/App/GesturePoster.swift`). This works from an ordinary
  user-space app; no kernel extension and no device emulation are involved.
  An earlier version of this document judged it out of scope; that was wrong.
  The layout is not guaranteed by Apple, so the helper has a `--self-test`
  that checks it against the running macOS.
* Chromium browsers apply a pinch only after it has passed a threshold
  (product of the updates above 1.5 or below 0.667 within one gesture,
  `RenderWidgetHostViewMac::PinchEvent`). The helper primes that threshold
  with one extra frame when the window under the pointer belongs to a
  Chromium application; see `host/macos/README.md`.
* Smart zoom (`NSEventTypeSmartMagnify`, the two-finger double tap of an
  Apple trackpad) is produced the same way, with HID event type "zoom
  toggle". The firmware recognises a two-finger double tap on the trackpad
  and sends an F19 marker (`src/input_processor_double_tap.c`,
  `&cg_smart_zoom`); the helper swallows it and posts the event.
* Not produced: rotation. The keyboard has no gesture to map to it.
* Why not on the keyboard alone: macOS recognises gestures only for Apple's
  own trackpads, whose driver takes raw finger contacts in a proprietary
  format. A keyboard would have to impersonate a Magic Trackpad completely.
  Those use Bluetooth Classic, which the nRF52840 cannot speak, and no
  microcontroller project is known to have achieved it even over USB.

### Windows

* Event source: a low-level keyboard hook (`WH_KEYBOARD_LL`) in the app
  process; no driver needed.
* Actions: `SendInput` with `Ctrl+wheel` (browser page zoom), `Ctrl+=/-`
  (browser zoom), or `Win++` / `Win+-` (Magnifier, view-only). The per-app
  choice can mirror what Logi Options+ does for that application.
* No special permission is required beyond running in the user session.

### Linux

* Event source: `evdev` (read the keyboard device) or `libinput`; to suppress
  events the app must grab the device (`EVIOCGRAB`) or run as a compositor
  plugin.
* Actions: `uinput` to emit `Ctrl+wheel` or the browser zoom shortcuts, or
  the desktop's own magnifier shortcuts (desktop-specific).

## Browser back/forward fallback (firmware only)

Browser back/forward does not need the companion app at all. Two zero-argument
behaviors, `&cg_back` and `&cg_forward` (`src/cg_nav.c`), send the shortcut of
the current Ctrl/GUI mode:

| mode | back | forward |
| --- | --- | --- |
| swap ON (macOS) | Command+[ | Command+] |
| swap OFF (Windows) | Alt+Left | Alt+Right |

The macOS chord is emitted as Ctrl+[ / Ctrl+] and the report-level Ctrl/GUI
exchange turns it into Command. Everything stays inside the firmware: the
host sees only the Toucan2 HID device, and no virtual device or driver is
created. An optional companion app could still intercept and change the
action, but it is not required.

## Protocol details

| Property | Value |
| --- | --- |
| Marker | HID keyboard usage F20 (0x6F), tap |
| Smart zoom marker | HID keyboard usage F19 (0x6E), tap, nothing after it |
| Standard chord | `Ctrl+=` / `Ctrl+-`; becomes `Command+=/-` with the Ctrl/GUI swap on |
| Order | marker tap, then chord tap, per pinch step |
| Suppression window | app-defined; 250–500 ms suggested |
| Fallback | no app: F20 ignored, chord performs normal browser zoom |
| Failure mode | app present but action fails: let the chord through |

The marker is a plain keyboard usage so it works on all operating systems and
is easy to observe with an event tap. Its only side effect on a host without
the app is an F20 keystroke, which has no standard meaning.

Alternative marker channels (not used now) would be a consumer-page usage or
a vendor-defined HID usage; those would need raw HID access and are harder to
handle on macOS/Windows.

## Acceptance criteria for the host app

1. With the app running and Accessibility permission granted, pinch on the
   Toucan2 trackpad performs the app-defined action and does **not** leave the
   standard zoom chord active.
2. With the app not running, or killed during use, pinch performs the normal
   browser zoom with no lost events.
3. F20 never reaches foreground applications while the app is running.
4. If the action cannot be performed, the standard chord is delivered
   instead (fail-open, never fail-closed).
5. The app must not react to a chord that is not preceded by a marker from
   the same device, so typing `Command+=` by hand keeps working.

## Status

* Firmware: implemented and built; prebuilt UF2 contains the F20 marker and
  the standard chord (correct since 1.7.1).
* macOS app: implemented (`host/macos`). Unit tests and the self-test pass on
  macOS 26.6.2. Acceptance with the keyboard is recorded in
  [VERIFICATION.md](VERIFICATION.md).
* Windows and Linux apps: not implemented. The keyboard's own chord is used
  there.

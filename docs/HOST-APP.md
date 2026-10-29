# Host companion app design (pinch zoom)

This document describes the optional companion application for the Toucan2
trackpad pinch gesture, the protocol between the firmware and the app, and the
fallback behaviour when the app is absent.

The app is **not implemented** in this repository. This document is the
design and the acceptance criteria for it. The firmware side of the protocol
is implemented and built (`src/cg_zoom.c`).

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

* Event source: a `CGEventTap` (keyDown/keyUp, listen-only or
  default-tap), which requires Accessibility permission for the app.
  `NSEvent` global monitors are not enough because the app must be able to
  suppress the chord.
* Active app detection: `NSWorkspace.shared.frontmostApplication`.
* Actions, in order of preference:
  1. the foreground app's own zoom action through the Accessibility API
     (menu item or an app-defined shortcut),
  2. the standard zoom chord (same as the fallback),
  3. the system Accessibility zoom (`Option+Command+=/-`), which needs
     "Use keyboard shortcuts to zoom" enabled.
* **Limitation:** the Apple trackpad's "smart zoom" is delivered as
  `NSEventTypeSmartMagnify`, and there is no public API to post that event.
  An app can consume it, but cannot create it for another app. Reproducing
  the real smart zoom would require private IOHIDEvent injection or a kernel
  driver, which is out of scope for a signed user-space app. The app should
  therefore treat "smart zoom" as "the foreground app's own zoom action".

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
  the standard chord.
* Host app: not implemented, not built, not tested. A macOS
  `CGEventTap` implementation and a Windows `WH_KEYBOARD_LL` implementation
  are the two natural starting points, and both need a real host to test.

# Toucan 2 Helper (macOS)

Turns the Toucan2 trackpad's pinch into the macOS magnify gesture, the one an
Apple trackpad produces: the view zooms under the pointer, the page size does
not change. Without the helper the keyboard's pinch performs the ordinary zoom
(Command+= / Command+-).

It works the same over USB and Bluetooth, because what it reads are ordinary
key events from the keyboard. Nothing is paired, flashed or configured on the
keyboard for it; firmware 1.7.1 or later is enough.

## Why a helper is needed

macOS recognises gestures only for Apple's own trackpads. Any other trackpad
is a plain mouse to it, and there is no HID report a keyboard could send that
means "pinch". The gesture has to be created on the Mac.

## How it works

For every pinch step the firmware sends two taps (`src/cg_zoom.c`):

1. the F20 marker,
2. the zoom chord, Command+= or Command+- (Ctrl instead of Command on a host
   whose Ctrl/GUI swap is off).

The helper watches key events. A chord that directly follows a marker (within
150 ms) is swallowed together with the marker and counted as one zoom step.
Steps are spread over several frames and posted as one continuous magnify
gesture, which ends a quarter of a second after the last step. A chord typed
by hand has no marker in front of it and is never touched.

If the helper is not running, is switched off, or has no Accessibility
permission, nothing is swallowed and the chord performs the ordinary zoom.

## Build and install

Needs the Swift compiler (Command Line Tools); no Xcode project.

```sh
host/macos/build.sh          # -> build/host-macos/Toucan 2 Helper.app
host/macos/install.sh        # copies it to ~/Applications and starts it
```

On first start macOS asks for **Accessibility** permission (System Settings >
Privacy & Security > Accessibility). The helper needs it to intercept the
marker and to post the gesture. The menu bar icon shows a warning sign until
the permission is granted; conversion starts by itself once it is.

The app is signed ad hoc. macOS ties the permission of such an app to its
exact contents: after a rebuild, remove the old "Toucan 2 Helper" entry from the
Accessibility list and allow the new one.

## Menu

| Item | Meaning |
| --- | --- |
| first line | converting / switched off / permission missing |
| pinch を変換する | switch conversion on or off |
| 感度 | how far one pinch step zooms (弱 0.05, 中 0.08, 強 0.12) |
| テスト画面を開く | a window that shows the gestures it receives; pinch over it |
| ログイン時に起動 | start the helper at login |
| 終了 | quit; the keyboard's ordinary zoom is back at once |

## Checking it

```sh
scripts/test-host-app.sh
```

runs the unit tests of the pure logic (`Sources/Core`) and then the built
app's `--self-test`. The self-test hands key events to the helper directly and
posts the gestures to its own process only, so no other application is
touched. It fails if a macOS update changes how magnify events are encoded.

## Privacy

The helper sees every key event, as any event tap does. It looks at the key
code of F20, `=` and `-` and at the modifier flags, and at nothing else. It
does not log, store or transmit anything, and it opens no network connection.
Its settings are two values in its preferences: on/off and the sensitivity.

## Limits

* F20 is taken as the marker whichever keyboard sends it. A key bound to F20
  on another keyboard does nothing while the helper converts.
* A Command or Ctrl key pressed by hand within 150 ms after a pinch step is
  taken for the chord's modifier, and applications do not see that press as
  an event of its own. Shortcuts typed afterwards still work, because every
  key event carries the modifier state.

* The gesture event layout is not a public API (`Sources/App/GesturePoster.swift`).
  It is the layout WebKit's test tools and several input utilities use, and it
  has been stable for years, but a macOS update can change it. Then the
  self-test fails and the helper should be switched off until it is adapted.
* A pinch arrives as steps, so the zoom is smoothed, not finger-exact.
* Rotation and the two-finger double-tap "smart zoom" are not produced.
* macOS only. On Windows the keyboard's own chord is used.

## Uninstall

Quit it from the menu, delete `~/Applications/Toucan 2 Helper.app`, and remove
its entry from the Accessibility list. If "ログイン時に起動" was on, switch it
off first.

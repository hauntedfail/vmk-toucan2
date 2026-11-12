# Toucan 2 Helper (macOS)

Gives the Toucan2 trackpad two gestures of an Apple trackpad on macOS:

* **Smart zoom**: two-finger double tap zooms to the content under the
  pointer, and back on the next double tap. Needs firmware 1.9.0.
* **Pinch**: the view zooms under the pointer, the page size does not change.
  Without the helper the keyboard's pinch performs the ordinary zoom
  (Command+= / Command+-). Needs firmware 1.7.1.

It works the same over USB and Bluetooth, because what it reads are ordinary
key events from the keyboard. Nothing is paired, flashed or configured on the
keyboard for it; firmware 1.7.1 or later is enough.

## Why a helper is needed

macOS recognises gestures only for Apple's own trackpads. Any other trackpad
is a plain mouse to it, and there is no HID report a keyboard could send that
means "pinch". The gesture has to be created on the Mac.

## How it works

### Smart zoom

The firmware recognises two two-finger taps within 250 ms and sends one tap
of F19. The helper swallows it and posts the system's smart magnify event at
the pointer, the event an Apple trackpad's two-finger double tap produces.
The application under the pointer does the rest. There is no keyboard
shortcut for smart zoom, so without the helper a double tap does nothing.

A single two-finger tap is still the right click. On a Mac it arrives 250 ms
later than it used to, because the keyboard has to wait for a possible
second tap. macOS does the same on its own trackpads when smart zoom is on.

### Pinch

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

### Chromium browsers

Chrome, Helium, Edge, Brave, Arc and other Chromium browsers ignore a pinch
until it has zoomed by more than 1.5x (or below 0.667x) within one gesture,
"to avoid accidental pinches". Fingers on a trackpad cross that with one
movement; a few pinch steps from the keyboard do not, and nothing would
happen. When the window under the pointer belongs to a Chromium application,
the helper therefore starts the gesture with one extra frame that takes the
browser to the edge of that threshold. The frame is not applied as zoom; the
first real step is. Whether an application is Chromium is read from its
bundle (it ships Chromium's crash handler), so no list of browser names has
to be kept. Applications that are not Chromium never get the extra frame:
they would zoom by it.

The menu shows which application the last pinch went to and whether it was
treated as Chromium. "Chromium 系 browser の補正" switches the extra frame
off and on.

The extra frame has one side effect. Chromium also passes every pinch update
to the page as a Ctrl+wheel event, so that pages which zoom by themselves
(maps, drawing tools) can do so. Such a page sees the extra frame as one
large zoom step at the start of each pinch. Switch the correction off for
those pages; an ordinary page then needs a long pinch before it reacts.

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
exact contents, so it has to be given again after every rebuild.
`install.sh` clears the old permission, and macOS asks again when the new
build starts.

## Menu

| Item | Meaning |
| --- | --- |
| first line | converting / switched off / permission missing |
| pinch を変換する | switch conversion on or off |
| 感度 | how far one pinch step zooms (弱 0.05, 中 0.08, 強 0.12) |
| Chromium 系 browser の補正 | the extra first frame for Chromium browsers (see above) |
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
code of F19, F20, `=` and `-` and at the modifier flags, and at nothing else. When
a pinch begins it asks the system which application owns the window under the
pointer (position and owner only; no window title or content, which is why no
Screen Recording permission is involved) and looks into that application's
bundle. It does not log, store or transmit anything, and it opens no network
connection. Its settings are three values in its preferences: on/off, the sensitivity
and the Chromium correction.

## Limits

* F19 and F20 are taken as markers whichever keyboard sends them. A key bound
  to F19 or F20 on another keyboard does nothing while the helper converts
  (F19 triggers smart zoom).
* Smart zoom only does something in applications that support it (Safari,
  Chromium browsers, Preview, PDF and image viewers, ...).
* A Command or Ctrl key pressed by hand within 150 ms after a pinch step is
  taken for the chord's modifier, and applications do not see that press as
  an event of its own. Shortcuts typed afterwards still work, because every
  key event carries the modifier state.

* The gesture event layout is not a public API (`Sources/App/GesturePoster.swift`).
  It is the layout WebKit's test tools and several input utilities use, and it
  has been stable for years, but a macOS update can change it. Then the
  self-test fails and the helper should be switched off until it is adapted.
* A pinch arrives as steps, so the zoom is smoothed, not finger-exact.
* Rotation is not produced.
* macOS only. On Windows the keyboard's own chord is used.

## Uninstall

Quit it from the menu, delete `~/Applications/Toucan 2 Helper.app`, and remove
its entry from the Accessibility list. If "ログイン時に起動" was on, switch it
off first.

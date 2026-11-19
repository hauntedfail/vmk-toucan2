# Verification report

This document keeps the verification methods apart: host tests, static checks
of the build output, and what was observed on the keyboard. The tables from
section 1 onwards and the logs directly in `docs/verification/` record the
original Ctrl/GUI feature build. Current artifact hashes are in `dist/*.sha256`.
A passing build or host test is not a claim about physical typing.

## Current: right half no longer hangs during trackpad use (1.10.0)

Report (the owner, 2026-11-19): after a multi-finger gesture the touch layer
sometimes stays on; switching the layer back by hand does not restore normal
use, and one or both halves have to be power-cycled, sometimes repeatedly.

- Diagnosis from the sources, not from a capture on the keyboard: a deadlock
  on the right half between Zephyr's input thread (waiting for a Bluetooth
  transmit context inside `bt_gatt_notify()`) and the system work queue
  (blocked by the trackpad driver on the full input queue; the only place
  where transmit contexts are freed). Details and source locations in
  DESIGN.md, "Trackpad events from the peripheral half". It accounts for the
  stuck layer (the release never leaves the right half), for the dead right
  half (keys are scanned on the blocked work queue) and for the power cycle
  (no watchdog). ZMK's current `service.c` queues input events and notifies
  from its work queue, which is the same change.
- Whether the right half's keys are dead when it happens has not been
  observed yet; it is the observation that would confirm the diagnosis on the
  keyboard.
- Host tests (`scripts/test-split-input.sh`, real C on a mocked platform),
  written before the code: 19 cases for the queue (order, merging, sync,
  saturation, full queue, wraparound) and 10 for the relay. The central one:
  with the sending thread stalled, 15000 motion events and the touch release
  are accepted without one call into the transport from the caller, and the
  release arrives after the merged motion. With the events sent from the
  caller, as ZMK v0.3.0 does, 23 checks fail. Sanitizer run clean.
- Build: both halves, no compiler warning from this module. The left UF2 is
  byte-identical to 1.9.0. Static checks: left 62, right 44 (new: the relay
  is configured and linked on the right half only, the trackpad's split
  handler calls the relay and not the transport, the relay's thread calls the
  transport). `call-targets.txt` shows the three call sites in the ELF.
- Independent review: no critical or high finding. It confirmed against the
  Zephyr and ZMK sources that the input thread can no longer block, that
  resubmitting the work item while it runs is safe, and the init order.
  Fixed after it: a merged event now closes its report at the newest waiting
  motion entry; a full queue is logged once per stall. Checked: the zoom
  processor is configured with `track-remainders`, so merging does not
  change the number of zoom steps.
- The relay thread's stack use (1536 bytes reserved; ZMK's own notification
  thread makes the same call with 756) was not measured on the device.
- Not flashed yet. The right half needs a bootloader key first (INSTALL.md).
  Flash tool for this half, outside the repository:
  `~/.local/share/toucan2/tools/flash_right_once.py`; it refuses a device
  that holds a central firmware and saves the current firmware first. Its
  refusals and the copy were exercised against a stand-in volume, not
  against the real bootloader.
- Acceptance is step 19 of the smoke test in INSTALL.md; the hang was
  intermittent, so it needs days of use.

Evidence: `docs/verification/split-input-relay/`. Right UF2: 390144 bytes,
SHA-256 `378c319540d48c20749d157044143f383e9e4d4cfbb118d58f27f899f395ed96`.
Left UF2 unchanged, SHA-256
`7d6cd18a52c46d2a0ead17d26443776f910626225b2a11f14ca51a9f8ace4773`.

## Smart zoom from a two-finger double tap (1.9.0)

Requirement (the owner, 2026-11-13): what was wanted all along is macOS
smart zoom, the two-finger double tap that zooms to the content under the
pointer, not the pinch conversion built in 1.8.x.

- Firmware: `src/input_processor_double_tap.c` holds a two-finger tap (the
  trackpad's BTN_1 press and release) back for 250 ms on an endpoint whose
  Ctrl/GUI swap is on. A second tap in the window taps `&cg_smart_zoom`
  (an F19 marker); a lone tap becomes `&mkp RCLK`. On other endpoints the
  events pass through unchanged.
- Host tests (`scripts/test-double-tap.sh`, real C on a mocked platform), 11
  cases: single tap, double tap, three taps, two slow taps, other events,
  other OS untouched, endpoint change in the middle, a release that never
  arrived, always-on mode, behavior error. `scripts/test-cg-keys.sh` checks
  that "smart" sends F19 alone. Written before the code.
- Helper: F19 is swallowed and answered with a `CGEvent` of type 29 whose HID
  event type is "zoom toggle" (22). The self-test shows that it arrives in
  AppKit as `NSEventTypeSmartMagnify` on macOS 26.6.2. 53 unit tests and the
  self-test pass.
- Both halves build without a compiler warning from this module. Static
  checks: left 60, right 35 (new: the processor is linked on the central half
  only, the devicetree wires right click then smart zoom with the swap
  requirement, the trackpad listener runs it). The right UF2 is
  byte-identical to the previous one.
- Independent review: no critical finding. It traced the event from the
  trackpad driver through the split to the processor, confirmed the thread
  model (input thread and system work queue, one atomic flag), that `&mkp`
  needs no real key position, and that adding the "Smart Zoom" behavior
  leaves the IDs of the behaviors saved by ZMK Studio unchanged (settings
  table mode). Fixed after it: a release that was swallowed in another
  processor chain can no longer be taken from a later, passed-through press.
  Documented: without the helper a double tap does nothing on a Mac; on the
  scroll layers the tap stays an immediate right click.
- Flashed to the left half on 2026-11-13: the image below was copied once to
  the bootloader volume at 00:14:10 JST and the keyboard was back on USB at
  00:14:23. The right half was not flashed. Toucan 2 Helper 1.9.0 is
  installed and has its Accessibility permission. Record:
  `~/.local/share/toucan2/backups/20261113-smart-zoom/`.
- **Not verified yet: use on the keyboard.** The owner has not yet reported
  the double tap. Acceptance is step 18 of the smoke test in INSTALL.md.

Evidence: `docs/verification/smart-zoom/`. Left UF2: 690176 bytes, SHA-256
`7d6cd18a52c46d2a0ead17d26443776f910626225b2a11f14ca51a9f8ace4773`.
Right UF2 unchanged, SHA-256
`740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.

## macOS pinch helper "Toucan 2 Helper" (1.8.2)

Added in 1.8.0 as "Toucan Pinch", renamed in 1.8.1, fixed for Chromium
browsers in 1.8.2.

- **Owner's result with 1.8.1 (2026-11-12): failed in the browser.** The
  gesture showed in the helper's test window but did nothing in the browser
  (Helium). Cause: Chromium applies a pinch only after its updates multiply
  to more than 1.5 or less than 0.667 within one gesture
  (`RenderWidgetHostViewMac::PinchEvent`); a few steps of 0.08 never get
  there. The checks of 1.8.0 did not catch it because they only showed that
  magnify events arrive, not what a browser does with them.
- Fix in 1.8.2: for a Chromium application under the pointer the gesture
  starts with a priming frame. The unit tests contain a model of the
  Chromium logic written from its source: without priming a three-step pinch
  leaves its zoom at 1.0 (this test reproduces the failure); with priming it
  zooms as far as an application without a threshold, in both directions and
  at all three sensitivities, and the priming frame itself is never applied.
  The self-test checks that the priming frame arrives as an event of its own
  and that Chrome, Helium and Safari are told apart by their bundles.
- Review of the fix: no critical finding; it re-read the Chromium sources
  (including the builder that turns the event into a pinch update) and
  confirmed the model. Changed after it: the window under the pointer is
  picked among floating panels too, not only ordinary windows; a pinch that
  turns before it crossed the threshold starts a new gesture instead of
  sending a larger priming frame; only positive Chromium results are cached.
  Read from the Chromium sources afterwards: a priming frame cannot be merged
  with a real frame into one applied update, but it does reach the page as a
  Ctrl+wheel event, which pages that zoom by themselves act on (documented;
  the correction can be switched off in the menu).
- Still a model, not the browser: whether Helium zooms has to be seen on the
  keyboard.

Requirement: on macOS the trackpad pinch must zoom like an Apple trackpad's
pinch (the view under the pointer, not the page size), over USB and
Bluetooth. The firmware is unchanged from 1.7.1; the gesture is created on
the Mac by `host/macos`.

- Feasibility on the running system (macOS 26.6.2): a `CGEvent` of type 29
  with the zoom fields set arrives in AppKit as `NSEventTypeMagnify` with the
  phases began / changed / ended.
- Unit tests of the pure logic (`host/macos/Sources/Core`, no AppKit): 50
  tests (36 before the Chromium fix). They cover which key events are swallowed (only a chord
  directly after the F20 marker, both modifier orders, held modifiers,
  key repeat, a lost key-up, the 150 ms window, disabling in the middle) and
  the gesture frames (began once, ended once, magnification adds up exactly,
  ending early). They were written before the code; the cases added after the
  review failed on the first implementation.
- Self-test of the built app (`--self-test`): key events are handed to the
  controller and the gestures are posted to its own process only. 15 checks
  pass: a marked step is swallowed completely, four steps make one gesture
  whose magnification adds up, a typed Command+= passes, nothing is produced
  while disabled, a half-seen step is dropped after the tap was switched off,
  and quitting closes an open gesture.
- Independent review with a security focus (the helper sees key events): no
  critical finding. It confirmed that no key data is logged, stored or sent,
  that there is no network or file access, and that the settings hold only
  on/off and sensitivity. Fixed after it: hardened runtime on the signature
  (no code injection into the permitted app), no swallowing of a key after a
  lost key-up, paired handling of the chord modifier when another modifier is
  held, closing the gesture and the tap on quit.
- Installed on 2026-11-12 as `~/Applications/Toucan 2 Helper.app` (1.8.1,
  replacing the 1.8.0 copy) and started;
  it waits for the Accessibility permission. Test log, tool versions and
  source hashes: `docs/verification/pinch-helper/`.
- **Not verified yet: with the keyboard.** Acceptance needs the owner: grant
  Accessibility, pinch over the helper's test window and in an application,
  over Bluetooth and over USB, and confirm that Command+= typed by hand still
  zooms the page.

## Pinch zoom chord fixed (1.7.1)

Defect: `src/cg_zoom.c` built the chord with
`APPLY_MODS(MOD_LCTL, direction == CG_ZOOM_IN ? EQUAL : MINUS)`. ZMK defines
`APPLY_MODS(mods, keycode)` as `(mods << 24 | keycode)`, so the compiler read
`((MOD_LCTL << 24) | (direction == CG_ZOOM_IN)) ? EQUAL : MINUS`: a bare
`EQUAL` for both directions. The build had warned about that line since the
pinch feature was added.

- Fix: `direction == CG_ZOOM_IN ? LC(EQUAL) : LC(MINUS)`. No other source
  passes an expression to these macros (`src/cg_nav.c` and the shield
  devicetree use single keys).
- Host test (`scripts/test-cg-keys.sh`): the real `cg_zoom.c` and `cg_nav.c`
  compiled against the key macros copied from the pinned ZMK checkout. It
  checks the encoded keycodes that reach ZMK: F20 tap, then Left Ctrl + `=`
  or Left Ctrl + `-`; and the four browser back/forward chords. On the old
  expression the compiler rejects the file, and with that warning disabled 11
  checks fail. All other host tests pass unchanged.
- Both halves build without a compiler warning from this module. Static
  checks: left 57, right 34. The right UF2 is byte-identical to the previous
  one.
- Independent review: approved. It confirmed the wiring (input processor
  index 0 = negative delta = `cg_zoom_out`, index 1 = positive delta =
  `cg_zoom_in`). Open: which sign the trackpad reports for fingers apart could
  not be read from the sources with certainty, and the defect hid it; check it
  on the keyboard (step 15 of the smoke test).
- Flashed to the left half on 2026-11-12: the image below was copied once to
  the bootloader volume at 22:46:17 JST and the keyboard was back on USB at
  22:46:30. The right half was not flashed. A read-only Studio snapshot taken
  at 22:31, before the flash, is identical to the one taken after the 1.6.0
  flash (five layers, 210 bindings, keymap SHA-256
  `bcbfe1084c979ed3170f157dd095a0708d931320cd6c89c20d20305b18eed9c2`). Record
  and snapshots: `~/.local/share/toucan2/backups/20261112-endpoint-swap/`.
- **Not verified yet: use on the keyboard.** The owner has not yet reported
  the pinch direction (step 15) or the per-device state (step 17).

Evidence: `docs/verification/pinch-zoom-keys/`. Left UF2: 688640 bytes, SHA-256
`895b60b3e6a70a11c33dd365aa7ac5b1592f41d398e6e65d1e634f060d905b6f`.
Right UF2 unchanged, SHA-256
`740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.

## Ctrl/GUI swap state per device (1.7.0, contained in 1.7.1)

Requirement: switching between the paired Mac and Windows PC must not need the
Ctrl/GUI toggle as a second step. The swap state is kept per endpoint (USB and
each BLE profile) and the report is built with the state of the endpoint that
is selected.

- `src/cg_toggle.c` keeps one bit per endpoint on the central half and reads
  the bit of `zmk_endpoints_selected()` whenever a report is built. Settings
  key `cg_toggle/endpoints`; until it exists every endpoint reads the old
  `cg_toggle/enabled`, so the update alone changes nothing. The peripheral
  code path is unchanged.
- Host tests, real C on a mocked platform (`scripts/test-cg-toggle.sh`): 25
  cases as the central half, 4 as the peripheral half, also under
  AddressSanitizer/UndefinedBehaviorSanitizer. The 17 cases that describe the
  per-device behaviour failed on the 1.6.0 source before the change. One case
  drives the real report wrapper: Left Ctrl is sent as Left GUI on the profile
  where the swap is on and as Left Ctrl on the others. All earlier host tests
  still pass (modifier exchange, report wrapper, 43 hold-tap cases, fuzz and
  differential).
- Both halves build. Static checks: left 57, right 34. New checks: the
  per-endpoint state exists only in the central image, and the build has the
  six endpoints the host tests assume. The left image stays in the application
  partition (payload end `0x0007B100`, settings at `0x000EC000`).
- The right UF2 is byte-identical to the 1.6.0 one, so the right half needs no
  flashing.
- Independent review: no critical or high findings. Applied: a check that the
  endpoint count of the build matches the tests, the end-to-end report case,
  and the notes on rollback and on re-paired profiles in DESIGN.md. Accepted
  as is: a settings load that ran a second time would overwrite an unsaved
  toggle (ZMK loads settings once, at boot; the 1.6.0 code had the same
  property).
- The 1.7.0 image was never flashed; the feature reached the keyboard with
  1.7.1 (see above). Acceptance is step 17 of the smoke test in INSTALL.md
  and is still outstanding.

Evidence: `docs/verification/endpoint-swap/`. Left UF2: 688640 bytes, SHA-256
`a681b0702cf4d8ba6508b0ac50a8434f2d4a543e1c9769cbf97c82916600c4d2`.
Right UF2 unchanged, SHA-256
`740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.

## Previous: Mod-Tap quick tap (release-based, 200 ms, 1.6.0)

Requirement: on a Mod-Tap key, tap, release, press again straight away and
hold, and the tap key is held (the host auto-repeats it), as on a QMK board.

- `src/behavior_hold_tap_qmk.c` is ZMK v0.3.0 `behavior_hold_tap.c` plus the
  release-based `quick-tap-ms`; the complete difference is
  `docs/verification/quick-tap/resolver-vs-upstream.diff`. The central build
  compiles it in place of the upstream file (one hold-tap object, listener still
  ahead of the keymap). `mt` keeps `hold-preferred` and a 200 ms tapping term and
  gains `quick-tap-ms = <200>`; `lt` is unchanged. The ZMK checkout is clean.
- Host tests, real C on a mocked platform: 43 cases pass, also under
  AddressSanitizer/UndefinedBehaviorSanitizer with the split fields compiled in.
  500 random sequences with quick tap enabled leave nothing held. 500 random
  sequences with quick tap disabled produce exactly the events of the upstream
  resolver, at the same times; that is the evidence that ordinary taps and
  holds are resolved as before. The 256-case modifier exchange and HID report
  tests pass as well.
- Both halves build. Static checks: left 55, right 33. The left image stays in
  the application partition, below settings storage at `0x000EC000`; startup
  settings reset is disabled. The right UF2 is byte-identical to the previous
  one, so the right half needs no flashing.
- Flashed to the left half on 2026-11-12: the image above (SHA-256
  `44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116`, 688128
  bytes) was copied once to the bootloader volume at 20:42:01 JST and the
  keyboard was back on USB at 20:42:14. The right half was not flashed.
- Studio keymap preserved: read-only snapshots taken after unlock at 20:41
  (before) and 20:45 (after) are byte-identical, five layers, 210 bindings, 30
  behavior IDs, keymap SHA-256
  `bcbfe1084c979ed3170f157dd095a0708d931320cd6c89c20d20305b18eed9c2`. Position
  40 is `mt RCTRL BSPC` in both. Record and snapshots are kept outside the
  repository in `~/.local/share/toucan2/backups/20261112-quick-tap/`.
- **Not verified yet: typing.** The owner has not yet reported the result of
  tap, re-press and hold on the flashed keyboard. Acceptance is step 16 of the
  smoke test in INSTALL.md, with `tests/manual/key-hold-check.html` showing
  what the host receives.
- Known from the 2026-11-05 debug logs and still open: on that day the right
  thumb middle key (position 40) was never seen held for longer than 106 ms by
  the central half, while its neighbours were (271 to 668 ms), and stock
  `quick-tap-ms` did fire. If the central still sees that key as a series of
  short presses, no quick-tap implementation can keep Backspace down on it.
  Check 2 of step 16 (press and hold for a second) shows this before anything
  else is concluded.

Evidence: `docs/verification/quick-tap/`. Left UF2: 688128 bytes, SHA-256
`44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116`, payload end `0x0007B000`. Right UF2 unchanged, SHA-256
`740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.

## Previous: standard ZMK Mod-Tap restored (2026-11-06, superseded)

The owner reported that ordinary taps failed on the experimental image of
2026-11-05 and asked for ordinary Mod-Tap. That build used the unmodified
upstream resolver with stock `mt` (hold-preferred, 200 ms, quick tap disabled).
It was flashed at 00:18 JST on 2026-11-06; read-only Studio readback matched
all five layers and 210 bindings before and after. Positions 24, 36, 37, 40
and 41 all use the one shared Mod-Tap behavior (ID 14); there is no separate
per-key sensitivity. The owner reported the right thumb key as still not fixed
on that image. Evidence: `docs/verification/stock-restore/`. Left UF2: 687616
bytes, SHA-256
`b2236663dd479980acbae3ae19032ec31603e55d255329b7b368dca06e9d36f4`; this is
the rollback image.

## Rejected Mod-Tap experiment (2026-11-05, historical, not current firmware)

That source is no longer in the tree (a copy is in the owner's private backup).
It differed from the current resolver in changing ordinary resolution as well:
`tap-preferred`, and a release exactly at the tapping term counted as a hold.

The repair keeps one ZMK v0.3 resolver for both Mod-Tap and Layer-Tap, with
stock device names and persistent Studio IDs. Only `mt` uses release-based
quick taps; it uses QMK-default `tap-preferred` and 200/200 ms terms.
The previous fork's handler-uptime timestamp and independent event queue have
been removed. QMK's release/press window, interruption and long-repeat-release
cases are covered by real-C host tests, not by a simulated replacement algorithm.

- Both firmware halves compile with the unchanged pinned toolchain.
- Strengthened static checks pass: central 51, peripheral 33, including exactly
  one resolver, listener ordering and every UF2 payload inside the application
  partition and outside settings storage. The storage DT label is `storage`;
  the old verifier searched for `storage_partition` and silently skipped that
  specific protection check. Missing partition evidence now fails verification.
  Startup settings reset must also be explicitly disabled. Negative fixtures
  enabling it or omitting the config on either half correctly fail verification.
- Real-C host tests: 45/45 pass, both normal and split-enabled AddressSanitizer /
  UndefinedBehaviorSanitizer builds. Existing 256-case modifier exchange and HID
  report-wrapper tests also pass. The mock follows the pinned Zephyr busy-bit
  cancellation contract and does not recursively run timers during `k_msleep`.
- An independent review found that an ineligible Mod-Tap release erased another
  key's newer repeat candidate. The fix records only eligible short uninterrupted
  taps. Regression tests cover both direct and buffered event sequences, in both
  key-role orientations. Focused independent follow-up passed all three previous
  findings (history, scheduler mock and startup-reset verification), and reran
  all 45 cases normally and with split + sanitizers. No material blocker was
  found in that review; this is not hardware verification.
- The 116-file pre-repair backup was hash-verified. No unrelated existing files
  changed; the right UF2 is byte-identical and all five fallback binding blocks
  are unchanged. The pinned ZMK checkout is clean.
- Pre-flash Studio snapshot: obtained read-only after unlock, with all five
  layers and 210 bindings. JSON and deterministic protobuf copies are verified
  and stored outside the repository. No set/save/reset RPC was used.
- Flash transport: the verified left image was copied once at 21:03 JST on
  2026-11-05 and Toucan USB re-enumeration was confirmed. An earlier attempt
  failed while opening the destination with `Device not configured`; it was
  not counted as a successful flash.
- Post-flash comparison passed: same device, five layers, 210 bindings,
  protobuf keymap hash and behavior IDs. Physical acceptance failed: the owner
  reported ordinary taps still unreliable and requested restoration to stock
  Mod-Tap. No key assignments or settings were reset.

Experimental evidence is in `docs/verification/modtap-repair/`; logs are retained
as historical evidence. The rejected left UF2 was 688128 bytes with SHA-256
`01dbf53c4338ae087ab188a67c8ea9d6bffa1eec0744194dee715dbb831d810b`.
Its payload ends at `0x0007B000`, below settings at `0x000EC000`.

The QMK reference is commit `f5db962110615fd263c3ebf9f0402e7c2b08fbe4`,
particularly `quantum/action_tapping.c` release-event assignment (508–512),
long-repeat cleanup (546–565), strict quick-tap/interruption check (603–610),
and unrelated-release handling (638–641). This does not identify the owner's
installed wings42 binary. The adaptation retains ZMK's shared buffering and
Layer-Tap behavior rather than importing every QMK edge case; unlike QMK's
early release when another tap-hold begins, an active repeat remains held until
physical release. See the scope notes in README.md.

## Original feature verification (historical baseline)

| Level | Status |
| --- | --- |
| Firmware build for both halves | **passes** |
| Static checks of the build output (Kconfig, devicetree, link, ELF, UF2) | **35 + 27 checks pass** |
| Host unit tests (modifier exchange, report wrapper, toggle semantics) | **passes** |
| Source-level tracing of every HID report path | **passes** (see `docs/research/zmk-pipeline-coverage.md`) |
| ZMK native_posix test suite | **not runnable on macOS** (Zephyr 3.5 POSIX arch is Linux-only); recipe provided below |
| Hardware-in-the-loop test | **not performed**; checklist in [INSTALL.md](INSTALL.md#6-hardware-smoke-test-after-flashing) |

## 1. Verified versions and inputs

| Item | Value |
| --- | --- |
| Host | macOS 26.6.2, Apple Silicon arm64 |
| ZMK | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` (v0.3.0) |
| Zephyr | `dacab4875df72109b96cc8977547a0dc04875bcd` (`v3.5.0+zmk-fixes`) |
| Zephyr SDK | 0.16.8 `macos-aarch64` |
| CMake / Ninja / dtc | 3.31.6 / 1.13.2 / 1.8.1 |
| Python / west | 3.11.14 / 1.5.0 |
| nanopb | `8c60555d6277a0360c876bd85d491fc4fb0cd74a` |
| zmk-studio-messages | `6cb4c283e76209d59c45fbcb218800cd19e9339d` |
| zmk-rgbled-widget | `8756cb7b8114069fa3c25c6f6c990f24988fceff` |
| zmk_driver_azoteq | `c329f309b7481e5723603550b15f48e24d0c8a6a` |
| zmk-input-zoom | `91bbe0c0e02145da50c9df798489479d28be1804` |
| Source used for the baseline | upstream `beekeeb/zmk-keyboard-toucan2` clone, same config/keymap |

Pinned in `config/west.yml`; `docs/verification/build-both-halves.log`
contains the full build log.

## 2. Build results

Both halves were built from scratch (pristine, `-p`) with the module as
`ZMK_EXTRA_MODULES`:

| Half | Command summary | Flash | RAM | UF2 |
| --- | --- | --- | --- | --- |
| left (central, display, Studio) | `toucan_left rgbled_adapter nice_view_gem`, `-S studio-rpc-usb-uart`, `CONFIG_ZMK_STUDIO=y` | 343 712 B (42.60 %) | 156 034 B (59.52 %) | 687 616 B |
| right (peripheral) | `toucan_right rgbled_adapter` | 194 256 B (24.07 %) | 38 164 B (14.56 %) | 388 608 B |
| baseline left (upstream, no feature) | same left command without the module | 342 096 B (42.40 %) | 155 898 B (59.47 %) | — |

The feature costs **1616 bytes of flash and 136 bytes of RAM** on the left half
compared with the upstream build. That covers the Ctrl/GUI swap and its state,
the pinch zoom behavior and the browser back/forward behaviors.

### Generated artifacts

| File | Size | SHA-256 |
| --- | --- | --- |
| `dist/toucan_left_zg_studio.uf2` | 687 616 | `aca645d40508d1c18a2b995f82ce9681fe299b82afaefbb62e500e1cd9b93033` |
| `dist/toucan_right.uf2` | 388 608 | `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a` |
| ELF of the left build (not shipped) | — | `cda0e4742377bfc23ee6e75d156649c7b6b9b5b84a25bf0d167fded7aeadefb7` |
| ELF of the right build (not shipped) | — | `0e43727115d3c1ec97b70d952e1663479dbb2fa4c35e8880fbd5d89f18df44d7` |

`dist/*.info` and `docs/verification/` hold the details:

* UF2 family ID `0xADA52840` (nRF52840), flash start `0x00027000` (the
  application partition).
* Left image ends at `0x0007AF00`; right image ends at `0x00056700`.
* Application partition: `0x00027000` + `0xC5000` (ends `0x000EC000`).
  Settings/storage partition starts at `0x000EC000`; the images are far below
  it, so a UF2 flash cannot touch the Studio keymap, BLE bonds or the persisted
  toggle state.
* The UF2 files are not interchangeable between the halves (different shields
  and peripheral/central roles).

## 3. Static checks (`scripts/verify-build.sh`)

Run on both build directories; full logs in
`docs/verification/verify-left.log` (35 checks) and `verify-right.log`
(27 checks). Checked items:

* `CONFIG_ZMK_CG_TOGGLE=y`, save delay configured, Studio build has
  `CONFIG_ZMK_STUDIO=y`, `CONFIG_ZMK_BEHAVIOR_METADATA=y`,
  `CONFIG_ZMK_BEHAVIOR_LOCAL_ID_TYPE_SETTINGS_TABLE=y`, `CONFIG_SETTINGS=y`.
* The OS-aware browser back/forward behaviors (`cg_back`, `cg_forward`) are
  present in the devicetree; they send Command+[ / Command+] or Alt+Left /
  Alt+Right depending on the Ctrl/GUI mode, entirely in firmware.
* The trackpad pinch processor is mapped to the two zoom behaviors
  (`bindings = <&cg_zoom_out>, <&cg_zoom_in>`) and both behavior nodes are
  present. The behavior emits an F20 marker followed by the standard zoom
  chord; without the optional host app the standard browser zoom is the
  fallback.
* `mt` retains the stock compatible and device name, hold-preferred and a
  200 ms tapping term, and has `quick-tap-ms = <200>` and none of the other
  optional hold-tap properties. `lt` retains its 200 ms tap-preferred
  configuration with quick tap disabled. The verifier requires exactly one
  hold-tap object, built from `src/behavior_hold_tap_qmk.c`, and checks that its
  listener is ordered before the keymap. Physical tapping is a separate
  acceptance test, not established by these properties.
* Devicetree contains exactly three `zmk,behavior-cg-toggle` nodes with
  `#binding-cells = <0>`, the expected `display-name` values
  ("Toggle Ctrl GUI", "Ctrl GUI Swap On", "Ctrl GUI Swap Off") and
  `toggle-mode` flip/on/off; they are not `/omit-if-no-ref/`, so an unused
  behavior is still built and selectable in Studio.
* The final link line contains
  `-Wl,--wrap=zmk_hid_get_keyboard_report` and
  `-Wl,--wrap=zmk_hid_get_boot_report` on the left build only (the HID code
  does not exist on the right half). The ELF contains
  `__wrap_zmk_hid_get_keyboard_report` and has no direct call sites left
  (checked by disassembly; see `docs/verification/symbols-and-layout.log`).
  The call sites that are redirected are exactly the four ZMK v0.3 report
  paths: `send_keyboard_report` (BLE notify and USB interrupt IN),
  `read_hids_input_report` (BLE GATT read), `get_report_cb` (USB
  `GET_REPORT`) and `zmk_usb_hid_send_keyboard_report`. The only direct call to
  the real getter is the wrapper's own `__real_` call.
* State symbols and the settings key (`cg_toggle/enabled`) are present; the
  settings save handler and the deep-sleep flush listener are linked in.
* UF2 header: magic words, nRF52840 family, start address == application
  partition start, image fits in the application partition, image ends before
  the settings partition.

## 4. Automated tests

`scripts/test-host.sh` (no Zephyr required) compiles the real source files
`src/cg_toggle.h` and `src/cg_toggle_report.c` against small ZMK stubs and runs
the unit tests:

```
PASS: cg_toggle modifier exchange (256 cases)
PASS: cg_toggle HID report wrapper
PASS: all host unit tests
```

Covered:

* all 256 possible modifier bytes against an independent reference
  implementation; left/right mapping, preservation of Shift/Alt and every
  other bit, involution, the full-byte no-op;
* the "off" path returns the untouched real report pointer (stock behaviour);
  the "on" path returns a copy, never modifies the real report, keeps the key
  bytes and returns to the real report when switched off;
* toggle-while-held: a logical Ctrl held across a toggle is reported as GUI,
  and the subsequent release lowers the logical bit to zero (nothing stuck);
* several modifiers at once: only the four Ctrl/GUI bits change;
* the flip/on/off target-state function (one press = one change, two flips
  restore the original state).

ZMK's own `native_posix_64` test framework could not be used here: the Zephyr
3.5 POSIX architecture refuses to build on macOS (`arch/posix/CMakeLists.txt`
contains a fatal error for `CMAKE_HOST_APPLE`). The runnable recipe on Linux /
the ZMK Docker image is:

```sh
cd <workspace>/zmk/app
ZMK_EXTRA_MODULES=<repo> ./run-test.sh tests/keypress/kp-press-release
```

The module's behavior/report code is also covered by the static and host tests
above; no test in this repository depends on a physical keyboard.

## 5. Requirement-to-evidence map

| Requirement | Evidence | Status |
| --- | --- | --- |
| Studio behavior named "Toggle Ctrl GUI", zero arguments | devicetree nodes, display-name, `#binding-cells = <0>`, metadata build flags, behavior-local-ID entries (+7, 23→30) | passes (static) |
| one press = one toggle, release does nothing | `cg_toggle_binding_pressed()` only path; release returns `ZMK_BEHAVIOR_OPAQUE`; target-state tests | passes (unit/static) |
| unused behavior kept for Studio | no `/omit-if-no-ref/`, `BEHAVIOR_DT_INST_DEFINE`, Studio build `ZMK_BEHAVIORS_KEEP_ALL`; verify script | passes (static) |
| never replaces existing bindings | fallback binding blocks match the pre-repair snapshot; stock behavior identity and parameter order retained; no Studio set/save/reset RPCs | passes (source); device readback tracked above |
| layer independent, all input paths | report-level transform; four report call sites redirected; per-path matrix in `docs/research/zmk-pipeline-coverage.md` | passes (source/static) |
| left/right separated, Shift/Alt/keys/mouse unchanged | exhaustive 256-case unit test; mouse report has no modifier byte | passes (unit) |
| off = stock behaviour | wrapper returns the real pointer when off; unit test | passes |
| persistent state, default off, survives reboot / power / deep sleep | settings handler + `settings_save_one`, key `cg_toggle/enabled` in ELF, 1 s debounce, deep-sleep flush listener in ELF; boot loads settings in `main.c` | source/build verified; hardware test pending |
| no unnecessary flash writes | debounce coalesces rapid toggles; one write per burst | source verified |
| toggle while keys held does not corrupt state | design (logical state untouched, report re-sent); unit test scenario | passes (unit/source); hardware test pending |
| preserve Studio keymap and pairings | no key binding changed; behavior device names unchanged (no `label`); settings-table local IDs load by name; UF2 range below storage partition | passes (static) |
| existing features unaffected | 76 checked existing custom/board/config files and right UF2 unchanged; both halves build and current static verification passes | passes (source/build/static), not a new physical test of every feature |
| macOS smart zoom from a two-finger double tap (current) | double-tap input processor sends an F19 marker on macOS endpoints; helper posts smart magnify; 11 real-C cases, 53 unit tests, self-test | host/build/static pass; flashed 2026-11-13; owner check pending |
| macOS pinch gesture from the trackpad, USB and Bluetooth (1.8.2) | helper app converts marker + chord into a magnify gesture; 36 unit tests, self-test on macOS 26.6.2 | host tests pass; owner check with the keyboard pending |
| pinch sends Ctrl+= / Ctrl+- after the F20 marker (1.7.1) | `LC()` applied to a single key; real-C test against ZMK's key macros | host/build/static pass; flashed 2026-11-12; owner check pending |
| Ctrl/GUI swap follows the selected device (1.7.0) | one state bit per endpoint, read when the report is built; 25 + 4 real-C cases; left 57/right 34 static checks | host/build/static pass; flashed 2026-11-12 with 1.7.1; owner check pending |
| tap, release, re-press and hold repeats the tap key on Mod-Tap (1.6.0) | release-based `quick-tap-ms = 200` in the single resolver; 43 real-C cases, fuzz, differential against upstream; left 55/right 33 static checks | host/build/static pass; flashed 2026-11-12 with the Studio keymap intact; owner typing test pending |
| ordinary Mod-Tap taps and holds unchanged | stock `mt` identity, hold-preferred, 200 ms; 500-sequence differential against the upstream resolver | passes (host); hardware test pending |
| QMK-style quick tap, 2026-11-05 experiment | tap-preferred variant, 45 mocked-platform cases | host/static passed, physical acceptance failed; removed |
| browser back/forward without a host app | `&cg_back` / `&cg_forward` firmware behaviors; host sees only the Toucan2 HID device | passes (static); hardware test pending |
| trackpad pinch has a standard-zoom fallback | pinch processor bound to the zoom behaviors; each step emits F20 + the standard zoom chord; without a host app the chord does the browser's normal zoom | passes (static); hardware test pending |

## 6. Explicitly not verified

* The Mod-Tap quick tap has not been exercised on hardware. Actual host-visible
  behaviour (including ordinary Mod-Tap timing, BLE
  reconnection, display and trackpad) is covered by the checklist in
  [INSTALL.md](INSTALL.md#6-hardware-smoke-test-after-flashing) and remains
  unverified here.
* No ZMK `native_posix_64` run (macOS host limitation, see section 4).
* The persisted state across a real power cycle / deep sleep was not exercised
  on hardware; the code path, settings handler, debounce and the sleep flush
  listener are present and linked (section 3).
* USB boot-protocol reports are wrapped in source but `CONFIG_ZMK_USB_BOOT` is
  off in the delivered build, so that code path was compiled out and not
  exercised.
* The browser back/forward behaviors and the pinch-to-zoom behavior (F20
  marker plus chord emission) were not exercised on hardware. The optional host app described in HOST-APP.md is
  design-only: it is not implemented, built or tested here. The real "smart
  zoom" gesture of an Apple trackpad cannot be emitted by ZMK or by a
  user-space host app through public APIs (see HOST-APP.md).

## 7. Residual risks

| Risk | Mitigation |
| --- | --- |
| `--wrap` silently absent from a future ZMK link line | `scripts/verify-build.sh` checks the ninja link line and the ELF symbols; build is pinned to ZMK v0.3.0 |
| Settings write lost if power is removed within the debounce window | 1 s debounce instead of ZMK's 60 s global default, plus synchronous flush when entering deep sleep |
| Pinch zoom standard chord depends on the "swap ON = macOS" assumption | documented in DESIGN.md; the chord is one line in `src/cg_zoom.c` if it needs to be swapped |
| Host app not implemented; F20 marker visible to hosts without the app | documented in HOST-APP.md; marker is a plain F20 tap with no standard meaning |
| Static report copy shared by concurrent readers | All v0.3 callers copy immediately; only USB `GET_REPORT`/notify could overlap in theory (single core, low risk); documented in DESIGN.md |
| Behaviour/display-name changes in a fork | no `label` property, names are part of the verified build; verify script checks them |
| Trackpad gesture chords with `LG`/`LC` follow the exchange | intended (embedded modifiers must be exchanged), documented for users |
| Quick-tap window (200 ms, measured release to press) may not suit every typing speed | ordinary devicetree property in `config/toucan.keymap`; documented in the README with the effect table, tune and rebuild |

## 8. Evidence files

* `docs/verification/build-both-halves.log` — pristine build logs of both
  halves produced by `scripts/build.sh` (warnings only, no errors).
* `docs/verification/verify-left.log`, `verify-right.log` — static checks.
* `docs/verification/host-tests.log` — unit test output.
* `docs/verification/dt-semantic-diff.log` — baseline vs feature devicetree
  comparison.
* `docs/verification/symbols-and-layout.log` — local-ID map counts, size
  comparison, `--wrap` call sites, settings key and display names in the ELF.
* `dist/*.sha256`, `dist/*.info` — artifact identification;
  `docs/verification/elf-sha256.txt` — hashes of the (not shipped) ELF files.
* `docs/research/zmk-pipeline-coverage.md` — independent source analysis of
  every HID path and the Studio/settings mechanisms.
* `docs/research/layout-shift-compat.md` — evaluation of the candidate
  external module.

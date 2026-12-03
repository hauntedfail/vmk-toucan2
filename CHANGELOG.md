# Changelog

Versions of the owner's Toucan2 firmware customizations. All of them are built
on ZMK v0.3.0 (`edf5c0814fd3ea202e43aad2d68fd32e882a518c`); the version numbers
below are this repository's own and are unrelated to the ZMK version.

A new feature raises the minor number, a fix to an existing feature raises the
patch number. Each released version is a commit on `main` with a `vX.Y.Z` tag.
The firmware does not report its version; identify an image by the SHA-256 of
its UF2 (`dist/*.uf2.sha256`). The macOS helper in `host/macos` carries the
version of the release it was added or changed in.

## 1.11.4 (2026-12-03)

Eliminate the residual ATT request freeze and L1-to-L2 race on split wake that
still left the right half unresponsive after sleep in 1.11.3.

- **Disable Zephyr 3.5's buggy `CONFIG_BT_ATT_RETRY_ON_SEC_ERR` path** (left
  half, `boards/shields/toucan/toucan_left.conf`): in Zephyr 3.5
  `subsys/bluetooth/host/att.c:att_error_rsp()`, `uint8_t set_sec_err` stores a
  signed `int` error code and checks `set_sec_err >= 0`, which is always true.
  GCC compiles away the `att_handle_rsp()` error return completely, so any
  `ATT_ERROR_RSP` (such as `BT_ATT_ERR_ATTRIBUTE_NOT_FOUND` or an `-EALREADY`
  race on `BT_ATT_ERR_INSUFFICIENT_ENCRYPTION` after L2 completes) cancels the
  30 s ATT timeout and wedges `chan->req` forever. Setting
  `CONFIG_BT_ATT_RETRY_ON_SEC_ERR=n` compiles out the broken branch without
  patching upstream Zephyr (the left half is only a GATT client toward the
  split peripheral; host BLE links use GATT server role).
- **Gate central GATT discovery and CCC subscriptions on `BT_SECURITY_L2`**
  (left half, `src/split_bt_central_vmk.c`): defer `bt_gatt_discover()` until
  `bt_conn_get_security(conn) >= BT_SECURITY_L2`, arming the 1500 ms readiness
  watchdog on L1 connect and starting discovery immediately when
  `split_central_security_changed()` reaches L2. Retry `bt_conn_set_security()`
  if the link remains at L1 and disconnect after `VMK_DISCOVER_RETRY_MAX`
  retries; also schedule a 100 ms retry when `split_central_chrc_discovery_func`
  ends (`!attr`) with missing subscriptions. This prevents unencrypted BAS
  reads from showing a false connected indicator while encrypted key/trackpad
  CCC writes race with link encryption.
- Expanded `tests/split-reconnect/test_split_bt_central.c` from 10 to 12 cases
  and added Kconfig plus `objdump` disassembly checks in
  `scripts/verify-build.sh` verifying `att_error_rsp` branches to
  `att_handle_rsp` and never calls `k_work_cancel_delayable`.
- Left UF2: SHA-256
  `7a5bf4a6297911992ca74fbe764713c6e5323a9279884eb33bddf275744dbae5`.
- Right UF2: unchanged from 1.11.2 / 1.11.3, SHA-256
  `0632b378acb948ca0aa91dda6a7a03bb16acc34e618e1231e51c94b1472a33a8`.

## 1.11.3 (2026-12-03)

Eliminate silent-right-input zombie links after sleep wake where the central
display shows the right half as connected (via an unencrypted Battery Service
read) while key and trackpad notifications remain inactive until reboot.

- **Proactively elevate split link security to `BT_SECURITY_L2`** (left half,
  `src/split_bt_central_vmk.c`): call `bt_conn_set_security(conn, BT_SECURITY_L2)`
  in `split_central_connected()` when below L2 so encrypted `position_state` and
  `input_event` CCC writes/notifications do not stall behind an unencrypted BAS
  read, and retrigger pending subscriptions on `security_changed()`.
- **Eliminate `sub_discover_params` aliasing and fix subscribe flags** (left
  half, `src/split_bt_central_vmk.c`): give `subscribe_params`,
  `batt_lvl_subscribe_params`, and `sensor_subscribe_params` dedicated
  `bt_gatt_discover_params` structs (BAS precedes `split_svc` in `toucan_right`'s
  GATT table), clear `ccc_handle` on slot release, and explicitly set both
  `BT_GATT_SUBSCRIBE_FLAG_VOLATILE` and `BT_GATT_SUBSCRIBE_FLAG_NO_RESUB` via
  `atomic_set_bit()` so every reconnect actively writes CCC descriptors.
- **Verify confirmed CCC subscriptions with a readiness watchdog** (left half,
  `src/split_bt_central_vmk.c`): attach `split_central_pos_subscribe_cb` and
  `split_central_input_subscribe_cb` completion callbacks, fix `input_slot_is_pending()`
  for `trackpad_split@0` (`reg = 0` via explicit `reg_valid`), preserve in-flight
  pending subscribe parameters (`pos_subscribe_pending` / `subscribe_pending`)
  across sibling recovery retries, and arm a 1500 ms readiness watchdog
  (`discover_retry_work`) that retries missing/failed subscriptions up to
  `VMK_DISCOVER_RETRY_MAX` times and disconnects a wedged link so both halves
  cleanly reconnect.
- Expanded `tests/split-reconnect/test_split_bt_central.c` from 4 to 10 cases
  and added ELF symbol checks for `split_central_pos_subscribe_cb` /
  `split_central_input_subscribe_cb` in `scripts/verify-build.sh`.
- Left UF2: SHA-256
  `593357e806c64ea656bd7ee6601605f928bfe34b3bd61aa5f0d9c1593a39ffe1`.
- Right UF2: unchanged from 1.11.2, SHA-256
  `0632b378acb948ca0aa91dda6a7a03bb16acc34e618e1231e51c94b1472a33a8`.

## 1.11.2 (2026-11-30)

Split BLE reconnect hardening across both halves to eliminate right-half
failure to reconnect after host or keyboard sleep.

- **Fix host-disconnect out-of-bounds write on central** (left half,
  `src/split_bt_central_vmk.c`): guard `split_central_disconnected()` on
  `peripheral_slot_index_for_conn(conn) >= 0` so disconnecting the host BLE
  link (e.g., macOS sleep) never emits a peripheral battery event with
  `source = (uint8_t)-EINVAL` (`234`), which previously zeroed
  `peripheral_battery_levels[234]` (`rl_enable` in Zephyr BLE Link Layer
  `.bss`). Also clear `batt_lvl_subscribe_params.value_handle` on slot
  release.
- **Harden central scanning, slot transitions, and GATT discovery** (left
  half, `src/split_bt_central_vmk.c`, `boards/shields/toucan/toucan_left.conf`):
  only set `is_scanning = true` after `bt_le_scan_start()` succeeds; retry
  transient scan errors with bounded delayable backoff (100 ms → 1000 ms);
  omit `BT_LE_SCAN_OPT_FILTER_DUPLICATE` so repeated directed advertisements
  from a waking right half are never suppressed; release the `CONNECTING`
  slot if `stop_scanning()` fails; retry transient `bt_gatt_discover()`
  failures (disconnecting to recover cleanly if retries exhaust); expand
  central BLE TX buffers (`CONFIG_BT_CONN_TX_MAX=16`,
  `CONFIG_BT_L2CAP_TX_BUF_COUNT=16`, `CONFIG_BT_BUF_ACL_TX_COUNT=16`).
- **Harden peripheral re-advertising after disconnect or failed connect**
  (right half, `src/split_bt_peripheral_vmk.c`,
  `boards/shields/toucan/toucan_right.conf`): switch `advertising_work` to
  delayable work with bounded retry backoff (50 ms → 500 ms) so transient
  `-ENOMEM`/`-EINVAL` while the disconnected `bt_conn` unwinds never halts
  advertising permanently; restart advertising on any non-zero `connected()`
  error (such as `BT_HCI_ERR_CONN_FAIL_TO_ESTAB`), not only
  `BT_HCI_ERR_ADV_TIMEOUT`; cancel pending retries on connect/disable; add
  connection pool headroom (`CONFIG_BT_MAX_CONN=2`).
- Added real-source host unit tests `scripts/test-split-reconnect.sh` (4
  central cases, 4 peripheral cases) and build-verification checks in
  `scripts/verify-build.sh`.
- Left UF2: SHA-256
  `f12188eabb58b218e88093587076125fa2ba890ac73f1e5aaeee1e61131e1aa5`.
- Right UF2: SHA-256
  `0632b378acb948ca0aa91dda6a7a03bb16acc34e618e1231e51c94b1472a33a8`.

## 1.11.1 (2026-11-29)

Trackpad coordinate corruption, split burst drop, and ghost-touch recovery
fixes across both halves.

- **Eliminate `int16_t` overflow in `zip_xy_scaler`** (left half,
  `boards/shields/toucan/toucan.dtsi`): changed `<&zip_xy_scaler 100 100>` to
  `<&zip_xy_scaler 1 1>`. ZMK's `input_processor_scaler.c` multiplies in
  `int16_t`, so `100:100` overflowed and inverted sign whenever merged split
  trackpad deltas reached `±328`.
- **Expand central split & input queues** (left & right halves,
  `toucan_left.conf` / `toucan_right.conf`): set
  `CONFIG_ZMK_SPLIT_BLE_CENTRAL_POSITION_QUEUE_SIZE=64` (stock default: `5`)
  and `CONFIG_INPUT_QUEUE_MAX_MSGS=64` (stock default: `16`) so BLE bursts from
  the peripheral relay do not silently drop `INPUT_BTN_TOUCH` release or axis
  events under `K_NO_WAIT`.
- **Shorten TPS43 stationary-touch recovery timeout** (right half,
  `boards/shields/toucan/toucan_right.overlay`): set `timeout-idle-touch = <10>`
  (stock default: 60 s) so a baseline-drift ghost touch transitions to idle and
  triggers automatic REATI recovery in ~15 s instead of ~65 s.
- Left UF2: SHA-256
  `c9fa997df4ebee1359b55a8d58b899c5952af80d68db56a02708c0e5cce20c32`.
- Right UF2: SHA-256
  `78bf0bdc78dc891c05528a6da80bb4ddcbd8b19049ef0aa0fda9fe6480493d3d`.

## 1.11.0 (2026-11-29)

VMK Toucan 2 firmware repository (`hauntedfail/vmk-toucan2`) release with
responsiveness, BLE link reliability, watchdog recovery, dynamic OS-aware
swipes, and `nice_view_gem` LCD status updates.

- **Eager key debounce** (both halves): `CONFIG_ZMK_KSCAN_DEBOUNCE_PRESS_MS=1`,
  `CONFIG_ZMK_KSCAN_DEBOUNCE_RELEASE_MS=5` (tunable via VMK Studio).
- **125 Hz active trackpad polling** (right half): `report-rate-active = <8>;`
  on `tps43_trackpad` (aligns with the 7.5 ms split BLE interval vs stock 13 ms).
- **Zero-delta relative motion filter** (right half,
  `CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL=y`): `src/split_input_queue.c` /
  `src/split_input_relay.c` drops redundant `INPUT_EV_REL` zero-value axis
  events while preserving `sync` boundaries.
- **Expanded BLE TX buffers & +4 dBm TX power**: `CONFIG_BT_CTLR_TX_PWR_PLUS_4=y`
  on both halves; `CONFIG_BT_CONN_TX_MAX=16`, `CONFIG_BT_L2CAP_TX_BUF_COUNT=16`,
  `CONFIG_BT_BUF_ACL_TX_COUNT=16` on the right half.
- **Split peripheral disconnect input guard** (left half,
  `CONFIG_VMK_SPLIT_DISCONNECT_GUARD=y`): `src/split_input_guard.c` /
  `src/split_input_guard_state.c` tracks held peripheral `INPUT_EV_KEY` codes
  (including `INPUT_BTN_TOUCH` / Layer 4 and mouse buttons) and synthesizes
  releases on split peripheral disconnect so Layer 4 or buttons cannot stick.
- **Hardware watchdog recovery** (both halves, `CONFIG_VMK_WATCHDOG=y`,
  `CONFIG_VMK_WATCHDOG_TIMEOUT_MS=5000`): `src/vmk_watchdog.c` arms `wdt0` with
  `WDT_OPT_PAUSE_IN_SLEEP` and feeds from the system workqueue.
- **Dynamic OS-aware 3-finger swipe behaviors** (`&cg_swipe_up`,
  `&cg_swipe_right`, `&cg_swipe_down`, `&cg_swipe_left` in `src/cg_swipe.c`):
  follows the per-endpoint Ctrl/GUI swap state (macOS Mission Control / Spaces
  when on, Windows Task View / Snap when off) without reflashing.
- **Scroll touch-layer release fix**: left half releases mouse layer 4 when a
  touch starts on base layer and ends while scroll layer 1 or 2 is held.
- **`nice_view_gem` LCD status updates**: displays active BLE profile index and
  per-endpoint CG swap badge (`CG` / `STD` / `ERR`).
- **Smooth scrolling toggle**: explicit `CONFIG_ZMK_POINTING_SMOOTH_SCROLLING=n`
  default in `toucan_left.conf` (tunable via VMK Studio).
- Left UF2: SHA-256
  `2811a795b85b040cfef289acf7b826adafd7fde4af5e4e7c9c4845faf54716da`.
- Right UF2: SHA-256
  `9d3ef56a0ac40c37aadecbbd855218c2ad7399f87c7d58bcfa268b864249407a`.

## 1.10.0 (2026-11-19)

Fix for the right half hanging during trackpad use. Symptom: after a
multi-finger gesture the layer that is active while the trackpad is touched
stays on, the right half no longer reacts, and one or both halves have to be
power-cycled.

- Cause (ZMK v0.3.0 with the Toucan2 trackpad driver, present in every
  earlier version): the right half sends each trackpad event to the left half
  from Zephyr's input thread, which waits without a timeout for a free
  Bluetooth transmit slot when the link between the halves is slow. The
  trackpad driver meanwhile fills Zephyr's input queue (16 events) from the
  system work queue and then blocks it, also without a timeout. Transmit
  slots are only freed on the system work queue, so neither side can
  continue. The right half's keys are scanned on the same work queue and die
  with it. The left half never receives "fingers lifted", so the touch layer
  stays on. There is no watchdog; only a power cycle ends it.
- Fix, right half only: trackpad events are put on a queue that never blocks
  and are sent by a thread of their own (`src/split_input_relay.c`,
  `src/split_input_queue.c`). Motion that piles up while the link is slow is
  merged, so the pointer and the scroll position arrive where they should;
  button and touch changes are kept in order. ZMK's later versions queue
  these events too; the ZMK checkout stays unpatched (linker `--wrap`).
- New host tests `scripts/test-split-input.sh` (19 cases for the queue, 10
  for the relay); new build checks for the right half.
- This is the first version that changes the right image. The right half has
  no bootloader key in the saved keymap; see `docs/INSTALL.md` for the way in.
- Right UF2: 390144 bytes, SHA-256
  `378c319540d48c20749d157044143f383e9e4d4cfbb118d58f27f899f395ed96`.
  Left UF2 unchanged from 1.9.0:
  `7d6cd18a52c46d2a0ead17d26443776f910626225b2a11f14ca51a9f8ace4773`.
- The rollback image for the right half is whatever it runs now; the flash
  tool saves it from the bootloader before writing. The right image built by
  this repository before 1.10.0 is
  `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`
  (`git show v1.9.0:dist/toucan_right.uf2`).
- Not flashed yet.
- Found on the way, not changed: lifting the fingers while layer 1 or 2 (the
  scroll layers) is held also leaves the touch layer on, because those layers
  replace the trackpad's processor chain. Touching the trackpad once without
  those layers clears it.

## 1.9.0 (2026-11-13)

macOS smart zoom from the trackpad: two-finger double tap zooms to the
content under the pointer, and back, as on an Apple trackpad.

- Firmware: a new input processor (`src/input_processor_double_tap.c`) on the
  left half. The trackpad reports a two-finger tap as the right mouse button.
  On an endpoint whose Ctrl/GUI swap is on (the host is a Mac), two such taps
  within 250 ms send the smart zoom marker (F19); a single tap is the right
  click, 250 ms later than before. On other endpoints nothing changes: the
  right click is immediate.
- Firmware: new behavior "Smart Zoom" (`&cg_smart_zoom`), also assignable to a
  key in ZMK Studio. Existing saved bindings keep their behavior IDs.
- Helper (Toucan 2 Helper 1.9.0): the F19 marker is swallowed and answered
  with the system's smart magnify event at the pointer. Without the helper a
  double tap does nothing on a Mac (there is no shortcut to fall back on).
- While a layer with its own trackpad processors is held (the scroll layers
  1 and 2), a two-finger tap stays an immediate right click.
- The pinch conversion of 1.8.x is unchanged.
- Left UF2: 690176 bytes, SHA-256
  `7d6cd18a52c46d2a0ead17d26443776f910626225b2a11f14ca51a9f8ace4773`.
  Right UF2 unchanged:
  `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.
- Flashed to the left half on 2026-11-13 at 00:14 JST.
- The rollback image is the 1.7.1 left UF2
  (`895b60b3e6a70a11c33dd365aa7ac5b1592f41d398e6e65d1e634f060d905b6f`,
  `git show v1.7.1:dist/toucan_left_zg_studio.uf2`).

## 1.8.2 (2026-11-13)

Fix: the helper's pinch did nothing in Chromium browsers (Helium, Chrome,
Edge, Brave, Arc, Electron apps).

- Chromium ignores a pinch until its updates multiply to more than 1.5 or
  less than 0.667 within one gesture. The helper's steps (0.05 to 0.12 each,
  gesture closed a quarter of a second after the last one) stayed inside that
  dead zone unless the pinch was long. The helper's own test window and
  applications without such a threshold were not affected, which is why the
  self-test of 1.8.0 passed.
- The helper now looks up the application under the pointer when a gesture
  begins. For a Chromium application the gesture starts with one extra frame
  that moves the browser to the edge of its threshold, so the first real step
  already zooms. Other applications get no extra frame.
- Chromium is recognised by the contents of the application bundle, not by a
  list of names. The menu shows the application the last pinch went to.
- Known side effect: a page that zooms by itself (maps, drawing tools) gets
  the extra frame as one large zoom step at the start of each pinch, because
  Chromium forwards every pinch update to the page. The menu item
  "Chromium 系 browser の補正" switches the extra frame off.
- `install.sh` clears the Accessibility permission of the previous build, so
  macOS asks again for the new one.
- Tests: the unit tests now include a model of Chromium's threshold taken
  from its source; with it a short pinch fails without the fix.
- Firmware unchanged.

## 1.8.1 (2026-11-12)

The macOS helper is renamed from "Toucan Pinch" to **Toucan 2 Helper**
(bundle identifier `local.toucan2.helper`). `host/macos/install.sh` removes
the old copy. macOS treats it as a new app, so the Accessibility permission
is granted to the new name. Firmware unchanged.

## 1.8.0 (2026-11-12)

macOS: the trackpad pinch becomes the pinch gesture of an Apple trackpad.

- New helper app **Toucan Pinch** (`host/macos`). It swallows the zoom chord
  that directly follows the keyboard's F20 marker and posts one continuous
  magnify gesture instead, so the view zooms under the pointer without the
  page changing size. A chord typed by hand is not touched.
- Works over USB and Bluetooth alike; it only reads ordinary key events.
- Fail-open: not running, switched off or without Accessibility permission,
  nothing is swallowed and the pinch performs the ordinary zoom.
- Menu bar item: on/off, three sensitivities, a test window, start at login.
- Firmware unchanged: the UF2 images are those of 1.7.1.
- Tests: `scripts/test-host-app.sh` (36 unit tests of the pure logic, and the
  built app's `--self-test`, which checks on the running macOS that the
  gesture events arrive, without touching another application).
- macOS cannot take a pinch from a non-Apple trackpad, and a keyboard cannot
  pass for a Magic Trackpad (those use Bluetooth Classic and a proprietary
  touch format), hence the helper. Details in `docs/HOST-APP.md`.

## 1.7.1 (2026-11-12)

Fix: trackpad pinch sent a bare `=` in both directions instead of the zoom
chord.

- `src/cg_zoom.c` passed a conditional expression to ZMK's `APPLY_MODS()`,
  which does not parenthesise its arguments; the result was always `EQUAL`
  without Ctrl. Present since 1.2.0. Pinch now sends the F20 marker followed by
  Ctrl+= (zoom in) or Ctrl+- (zoom out), which the Ctrl/GUI swap reports as
  Command+=/- on a host whose swap is on.
- New host test `scripts/test-cg-keys.sh`: the real `cg_zoom.c` and `cg_nav.c`
  against the key macros of the pinned ZMK checkout.
- To check on the keyboard: fingers apart must zoom in. The wiring from the
  input processor to the two behaviors is consistent; the sign the trackpad
  reports was not visible while both directions sent the same key.
- Left UF2: 688640 bytes, SHA-256
  `895b60b3e6a70a11c33dd365aa7ac5b1592f41d398e6e65d1e634f060d905b6f`.
  Right UF2 unchanged:
  `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.
- Contains 1.7.0, which was built but never flashed.
- Flashed to the left half on 2026-11-12 at 22:46 JST.

## 1.7.0 (2026-11-12)

Ctrl/GUI swap: the state is kept per connected device, so switching between
the Mac and the Windows PC no longer needs the toggle key as a second step.

- USB and each Bluetooth profile have their own state. Selecting another
  profile brings that host's state with it. The toggle keys change the state
  of the device the keyboard is sending to. Pinch zoom and browser
  back/forward follow the same state.
- After the update every device starts with the state the keyboard had
  before. Press the toggle key once on the hosts that need the other setting;
  from then on it is remembered.
- Stored as `cg_toggle/endpoints`; the old `cg_toggle/enabled` is left in
  place, so 1.6.0 can be flashed back without losing its state.
- Left UF2: 688640 bytes, SHA-256
  `a681b0702cf4d8ba6508b0ac50a8434f2d4a543e1c9769cbf97c82916600c4d2`.
  Right UF2 unchanged:
  `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.
- The rollback image is the 1.6.0 left UF2
  (`44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116`,
  `git show v1.6.0:dist/toucan_left_zg_studio.uf2`).
- Built and tagged, never flashed; superseded by 1.7.1 the same day.

## 1.6.0 (2026-11-12)

Mod-Tap: tap, release, press again straight away and hold now holds the tap
key, as on a QMK board.

- `quick-tap-ms` on `&mt` is measured from the release of the previous tap to
  the next press of the same key (200 ms), as QMK's `QUICK_TAP_TERM` is.
  Ordinary tap and hold resolution is the upstream one (hold-preferred, 200 ms).
  Layer-Tap is unchanged.
- The central build compiles `src/behavior_hold_tap_qmk.c` in place of the
  upstream `behavior_hold_tap.c`; the ZMK checkout stays unpatched.
- Left UF2: 688128 bytes, SHA-256
  `44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116`.
  Right UF2 unchanged:
  `740d2951e9084d084306348dff26a60bb58023e14134976b0c74ef7d573eea1a`.
- Flashed to the left half on 2026-11-12 at 20:42 JST. The Studio keymap was
  byte-identical before and after. The owner's typing test is recorded in
  `docs/VERIFICATION.md`.

## Not versioned (2026-11-05 and 2026-11-06)

Two images were flashed between 1.5.0 and 1.6.0 without a commit of their own.

- 2026-11-05: experimental tap-preferred resolver. Rejected by the owner
  (ordinary taps unreliable). Left UF2 SHA-256
  `01dbf53c4338ae087ab188a67c8ea9d6bffa1eec0744194dee715dbb831d810b`.
- 2026-11-06: stock ZMK Mod-Tap restored, quick tap disabled. This is the
  rollback image for 1.6.0. Left UF2 SHA-256
  `b2236663dd479980acbae3ae19032ec31603e55d255329b7b368dca06e9d36f4`.

## 1.5.0 (2026-10-29, `134bab1`)

Stock ZMK quick tap enabled on `&mt` (`quick-tap-ms = <250>`, press to press).
Left UF2 SHA-256
`aca645d40508d1c18a2b995f82ce9681fe299b82afaefbb62e500e1cd9b93033`.

## 1.4.0 (2026-10-29, `d0f4667`)

OS-aware browser back and forward behaviors.

## 1.3.0 (2026-10-27, `8cce95a`)

Pinch zoom marker with a fallback to standard zoom.

## 1.2.0 (2026-10-27, `608eca8`)

Trackpad pinch mapped to OS-aware view-only zoom.

## 1.1.0 (2026-10-26, `89b4329`)

Toggle Ctrl GUI: Ctrl and GUI exchanged by a persistent toggle.

## 1.0.0 (2026-07-28, `6882c95`)

Toucan2 configuration as published upstream, before the owner's customizations.

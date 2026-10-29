# Verification report

This document separates what was verified with which method. "Hardware" means
a physical Toucan2; none was available during this work, so no claim in this
document is a hardware test result.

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
* The built-in Mod-Tap behavior has QMK's quick tap enabled
  (`quick-tap-ms = <250>` on `&mt` in `config/toucan.keymap`). The check reads
  the property from the generated devicetree of the central build; a tap
  followed by a press-and-hold therefore repeats the tap keycode (for example
  Backspace) instead of resolving to the hold (Command).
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
| never replaces existing bindings | no binding is changed in `config/toucan.keymap` (the only addition is the `&mt` quick-tap property); DT semantic comparison: 173 vs 180 nodes, seven added behavior nodes, exactly two property differences (the trackpad pinch mapping and `mod_tap`'s `quick-tap-ms`) | passes |
| layer independent, all input paths | report-level transform; four report call sites redirected; per-path matrix in `docs/research/zmk-pipeline-coverage.md` | passes (source/static) |
| left/right separated, Shift/Alt/keys/mouse unchanged | exhaustive 256-case unit test; mouse report has no modifier byte | passes (unit) |
| off = stock behaviour | wrapper returns the real pointer when off; unit test | passes |
| persistent state, default off, survives reboot / power / deep sleep | settings handler + `settings_save_one`, key `cg_toggle/enabled` in ELF, 1 s debounce, deep-sleep flush listener in ELF; boot loads settings in `main.c` | source/build verified; hardware test pending |
| no unnecessary flash writes | debounce coalesces rapid toggles; one write per burst | source verified |
| toggle while keys held does not corrupt state | design (logical state untouched, report re-sent); unit test scenario | passes (unit/source); hardware test pending |
| preserve Studio keymap and pairings | no key binding changed; behavior device names unchanged (no `label`); settings-table local IDs load by name; UF2 range below storage partition | passes (static) |
| existing features unaffected | semantic DT diff (only additions + the intended pinch mapping and quick-tap property changes), config diff (only module options), size delta +1616 B flash / +136 B RAM; upstream shields/drivers unchanged | passes (build/static) |
| QMK-style quick tap on Mod-Tap | `quick-tap-ms = <250>` on `&mt` in `config/toucan.keymap`; property present in the generated devicetree; `scripts/verify-build.sh` check "mod-tap quick-tap-ms enabled"; ZMK v0.3 holds the tap keycode down at the quick-tap decision, so the host auto-repeats it | passes (static/source); hardware test pending |
| browser back/forward without a host app | `&cg_back` / `&cg_forward` firmware behaviors; host sees only the Toucan2 HID device | passes (static); hardware test pending |
| trackpad pinch has a standard-zoom fallback | pinch processor bound to the zoom behaviors; each step emits F20 + the standard zoom chord; without a host app the chord does the browser's normal zoom | passes (static); hardware test pending |

## 6. Explicitly not verified

* No physical Toucan2 was flashed. Everything about actual host-visible
  behaviour (including modifier timings, the Mod-Tap quick-tap window, BLE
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
| Quick-tap window (250 ms, measured press to press) may not suit every typing speed | ordinary devicetree property in `config/toucan.keymap`; documented in the README with the effect table, tune and rebuild |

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

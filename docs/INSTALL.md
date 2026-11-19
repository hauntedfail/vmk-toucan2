# Install guide

This document covers three things:

1. flashing the prebuilt firmware without touching the existing keyboard
   settings, keymap or Bluetooth pairings,
2. building the firmware yourself from this repository,
3. verifying the result (including the part that only a physical keyboard can
   verify).

The feature only changes how the Ctrl and GUI modifier bits are reported to the
host. It does not change the keymap, the layers, the shields, the trackpad
drivers or the ZMK Studio keymap storage.

## 1. Before you start

You need:

* a Beekeeb Toucan2 with two Seeed Studio XIAO nRF52840 (Plus) controllers,
* the firmware files from `dist/` (left with ZMK Studio, right),
* a USB-C data cable,
* optionally the ZMK Studio web app (<https://zmk.studio>) in Chrome or Edge.

The firmware in `dist/` was built from ZMK v0.3.0 with the exact dependency
commits listed in [VERIFICATION.md](VERIFICATION.md). The official Beekeeb
firmware for the Toucan2 is built from the same upstream configuration, so the
shields, display and trackpad drivers are the upstream ones.

## 2. Flashing (no settings reset)

Flashing a UF2 writes the application partition only (see
[VERIFICATION.md](VERIFICATION.md) for the partition offsets). The settings
partition, which holds the ZMK Studio keymap, the BLE pairing information and
this feature's persisted state, is **not** erased by a normal UF2 flash.

:::danger Do not use `settings_reset`

Upstream's `build.yaml` also builds a `settings_reset` firmware. Do **not**
flash it to install this feature, and do not use ZMK Studio's "Restore Stock
Settings" action. Both erase the stored keymap, the BLE bonds and the
persisted Ctrl/GUI state. They are only for troubleshooting a keyboard whose
settings are already broken.

:::

### Left half (central, display, trackpad, ZMK Studio)

1. Read the file names carefully: the left firmware is
   `toucan_left_zg_studio.uf2`.
2. Before entering the bootloader, unlock Studio and take a read-only snapshot
   of every layer. Do not reassign a key, save changes or restore stock settings.
3. Use the existing bootloader key on the left half. This procedure does not
   require access to the physical reset button. Confirm the expected XIAO UF2
   drive (for example `XIAO-BOOT`), not just any newly attached volume.
4. Copy `toucan_left_zg_studio.uf2` once. On macOS, do not run `sync`, list the
   volume or perform further volume I/O after the copy; check USB re-enumeration
   instead. Do not start a second writer if the first copy stalls.
5. After the controller reboots as Toucan, unlock Studio and compare every
   layer with the pre-flash snapshot. Then perform the Mod-Tap smoke test below;
   re-enumeration alone does not prove the repaired behavior is working.

### Right half (peripheral, trackpad)

Version 1.10.0 changes the right image (the fix for the right half hanging
during trackpad use); every earlier version left it alone. The right firmware
is `toucan_right.uf2`; never substitute the central image.

The right half has no USB function while its firmware runs, and the owner's
saved keymap has no bootloader key on the right half (the one on layer 4,
top-left key, restarts the left half only: `&bootloader` acts on the half
whose key was pressed). To get the right half into its bootloader without the
reset button:

1. In ZMK Studio, put **Bootloader** on a key of the right half and save.
   This is a change to the saved keymap and is the owner's to make. Prefer a
   layer that is reached with a key (layer 1 or 2) over layer 4, which is
   only on while the trackpad is touched: should a right image ever break
   the trackpad, a key on layer 4 could not be reached, and the reset button
   is not accessible. The key can stay afterwards.
2. Connect the right half to the computer with a USB cable. The left half
   stays as it is (Bluetooth or its own cable); the halves must be connected
   to each other, because the left half resolves the key and sends the
   command back to the right half.
3. Hold the layer key and press that key. `XIAO-BOOT` appears.
4. Copy `toucan_right.uf2` once; do not touch the volume afterwards. The
   volume disappears when the bootloader restarts into the new firmware.
   There is no USB re-enumeration to watch for on this half.
5. The halves reconnect on their own. Check the keys of the right half and
   the trackpad, then run step 19 of the smoke test.

Before writing, make sure the mounted bootloader is the right half's: the
left half's bootloader looks identical. The left half is the one whose
"Toucan" USB device has just left the bus, and the one whose `CURRENT.UF2`
contains the central firmware.

The two files are not interchangeable: the right half has no ZMK Studio
support and no display, and the left half is the only half that builds HID
reports.

### Checking the flash

The UF2 files are nRF52840 images (UF2 family ID `0xADA52840`). You can check
that a downloaded file is the one that was verified here:

```sh
cd dist
shasum -a 256 -c toucan_left_zg_studio.uf2.sha256
shasum -a 256 -c toucan_right.uf2.sha256
```

Current SHA-256 values are also listed in [../dist/README.md](../dist/README.md).
The original-build tables in VERIFICATION.md are historical, not current hashes.

## 3. What happens to your existing settings

* **ZMK Studio keymap:** kept. The built-in key bindings are unchanged; only
  the compiled Mod-Tap policy is adjusted in `config/toucan.keymap`. The stored
  keymap keeps overriding the fallback bindings. Nothing in this installation
  asks you to "Restore Stock Settings".
* **Behavior identity:** ZMK Studio stores behavior local IDs together with
  the behavior *device name*. This firmware does not rename, replace or
  renumber any existing behavior (in particular `&kp` stays `key_press` and
  `&mt` stays `mod_tap`). The Mod-Tap quick tap adds no behavior identities. The
  existing Ctrl/GUI, zoom and navigation behavior names are retained, and
  previously stored IDs keep resolving through the persistent settings table.
  Evidence: [VERIFICATION.md](VERIFICATION.md) and
  `docs/verification/`.
* **BLE pairings / USB settings:** kept (settings partition is not touched).
* **Ctrl/GUI state:** new setting, defaults to "off" on a keyboard that has
  never used it.

If you ever do want a clean slate, the normal ZMK procedure is to flash
`settings_reset` first and then the desired firmware: that is supported, it is
just not part of this installation.

## 4. Building from source

### 4.1 Verified toolchain versions

The firmware in `dist/` was built on macOS with the following versions. Other
recent versions of the same tools normally work; these are the ones that were
verified.

| Tool | Version |
| --- | --- |
| Host | macOS 26.6.2, Apple Silicon (arm64) |
| ZMK | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` (v0.3.0) |
| Zephyr | `dacab4875df72109b96cc8977547a0dc04875bcd` (v3.5.0+zmk-fixes) |
| Zephyr SDK | 0.16.8, `macos-aarch64` |
| CMake | 3.31.6 |
| Ninja | 1.13.2 |
| Python | 3.11.14 (in a venv) |
| west | 1.5.0 |
| dtc | 1.8.1 (Homebrew) |
| protobuf (Python) | 7.36.2, matching the system `protoc` |
| setuptools | 80.10.2 (provides `pkg_resources` for the nanopb generator) |

The exact module commits are pinned in `config/west.yml`.

### 4.2 Install the host tools (macOS example)

```sh
# Device tree compiler and build tool
brew install dtc ninja

# CMake 3.31 (the Homebrew CMake 4.x series is too new for this Zephyr branch)
curl -L -o /tmp/cmake.tar.gz \
  https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-macos-universal.tar.gz
tar -C ~/toolchain -xzf /tmp/cmake.tar.gz

# Zephyr SDK 0.16.8
mkdir -p ~/zephyr
curl -L -o /tmp/zephyr-sdk.tar.xz \
  https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v0.16.8/zephyr-sdk-0.16.8_macos-aarch64.tar.xz
tar -C ~/zephyr -xJf /tmp/zephyr-sdk.tar.xz

# Python environment (uv is optional; python3.11 -m venv works too)
uv python install 3.11
uv venv --python 3.11 ~/zmk-toucan2/.venv
uv pip install --python ~/zmk-toucan2/.venv/bin/python west
```

For Linux/CI, use the `zmkfirmware/zmk-build-arm:stable` Docker image
instead, which already contains the toolchain. The commands below are the
same.

### 4.3 Create a west workspace

The repository root is itself a ZMK module (`zephyr/module.yml`). Because a
module directory cannot also be the west workspace top directory, the
workspace is created next to the repository and uses a small copy of
`config/west.yml` as its manifest repository:

```sh
export REPO=/path/to/toucan2-cg-toggle
mkdir -p ~/zmk-toucan2/config
cp "$REPO/config/west.yml" ~/zmk-toucan2/config/west.yml
cd ~/zmk-toucan2
~/zmk-toucan2/.venv/bin/west init -l config
~/zmk-toucan2/.venv/bin/west update
~/zmk-toucan2/.venv/bin/west zephyr-export
uv pip install --python .venv/bin/python \
  -r zephyr/scripts/requirements-base.txt
# The nanopb generator used for ZMK Studio needs pkg_resources and a Python
# protobuf version matching the system protoc:
uv pip install --python .venv/bin/python "setuptools<81" "protobuf==7.36.2"
```

`scripts/setup-workspace.sh` automates the workspace creation.

### 4.4 Build both halves

```sh
cd "$REPO"
export ZEPHYR_SDK_INSTALL_DIR=$HOME/zephyr/zephyr-sdk-0.16.8
export PATH=$HOME/toolchain/cmake-3.31.6-macos-universal/CMake.app/Contents/bin:$HOME/zmk-toucan2/.venv/bin:$PATH
ZMK_APP=$HOME/zmk-toucan2/zmk/app scripts/build.sh
```

`scripts/build.sh` runs, for each half, the equivalent of:

```sh
west build -p -s zmk/app -d build/toucan_left -b seeeduino_xiao_ble \
  -S studio-rpc-usb-uart -- \
  -DSHIELD="toucan_left rgbled_adapter nice_view_gem" \
  -DZMK_CONFIG="$REPO/config" \
  -DZMK_EXTRA_MODULES="$REPO" \
  -DCONFIG_ZMK_STUDIO=y

west build -p -s zmk/app -d build/toucan_right -b seeeduino_xiao_ble \
  -- -DSHIELD="toucan_right rgbled_adapter" \
  -DZMK_CONFIG="$REPO/config" \
  -DZMK_EXTRA_MODULES="$REPO"
```

`-DZMK_EXTRA_MODULES` points at the repository root, which is the module that
provides the "Toggle Ctrl GUI" behavior. The left build uses the
`studio-rpc-usb-uart` snippet and `CONFIG_ZMK_STUDIO=y` exactly like upstream's
`build.yaml`.

The output is written to `dist/toucan_left_zg_studio.uf2` and
`dist/toucan_right.uf2`, together with `.sha256` files.

### 4.5 Build with GitHub Actions (optional)

If you push this repository to GitHub, `.github/workflows/build.yml` (the
upstream reusable workflow) works unchanged: because `zephyr/module.yml` exists
at the repository root, the workflow automatically adds the repository as
`ZMK_EXTRA_MODULES`. The `settings_reset` entry in `build.yaml` is upstream's
and is not needed for installation.

## 5. Verify the build

```sh
cd "$REPO"
./scripts/test-host.sh                     # host unit tests, no Zephyr needed
NM=$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin/arm-zephyr-eabi-nm \
  ./scripts/verify-build.sh build/toucan_left_zg_studio
NM=$ZEPHYR_SDK_INSTALL_DIR/arm-zephyr-eabi/bin/arm-zephyr-eabi-nm \
  ./scripts/verify-build.sh build/toucan_right
```

The verification script checks the generated Kconfig, the devicetree behavior
nodes and display names, the `--wrap` link flags, the ELF symbols, the UF2
family/address fields and that the image fits in the application partition
without touching the settings partition. What it cannot check is the behaviour
on real hardware; see the checklist below and [VERIFICATION.md](VERIFICATION.md).

## 6. Hardware smoke test (after flashing)

Build and host-test results are not physical-device verification. This list
is the acceptance procedure for the device. It uses a keyboard/event viewer at
the OS level (macOS: "Keyboard Viewer" or any online keycode tester; Windows:
"Keyboard Tester"; or `evtest`/`wev` on Linux). `L` and `R` mark the left and
right half; any key position can be used.

1. Connect the left half over USB. Keep the output on USB.
2. Confirm the keyboard still types normal text and the display/trackpad work.
3. **Exchange off (default):** press L-Ctrl and the GUI key. The host must see
   L-Ctrl and L-GUI respectively.
4. **Toggle on:** press the key that is assigned to "Toggle Ctrl GUI" (from
   ZMK Studio, see [STUDIO.md](STUDIO.md)), then:
   * L-Ctrl is reported as L-GUI, R-Ctrl as R-GUI (if a right Ctrl key exists
     on your keymap),
   * L-GUI is reported as L-Ctrl, R-GUI as R-Ctrl,
   * Shift, Alt, normal letters and mouse/trackpad movement are unchanged.
5. **Layers:** repeat step 4 from a second layer (e.g. NAV) and with a key on
   the right half.
6. **Mod-Tap / Hold-Tap:** hold a `&mt LCTRL …` key. The report shows L-GUI
   while the swap is on. Release it: the modifier must be released.
7. **Macro / embedded modifier:** press a key that sends a macro containing
   `&kp LCTRL`, and a key bound to `LC(A)` or `LG(C)`. Both the explicit and the
   embedded modifiers must follow the swap (e.g. `LC(A)` reports GUI+A while
   the swap is on).
8. **Toggle while held:** hold L-Ctrl, press the toggle key, keep holding, then
   release L-Ctrl. The host must see L-Ctrl if the state ended up "off" (or
   L-GUI if it ended up "on") and **no modifier may stay stuck**. Repeat the
   other way round.
9. **Multiple held modifiers:** hold L-Ctrl + L-Shift + L-Alt, toggle, release
   one by one. Every release must clear exactly its bit and Shift/Alt must not
   change.
10. **Persistence:** toggle the exchange on, wait at least two seconds, then
    power-cycle the keyboard. The state must still be "on". Repeat after
    letting the keyboard enter deep sleep (default idle timeout is 60 minutes,
    or use the soft-off key if your keymap has one).
11. **Studio:** assign "Toggle Ctrl GUI" to a free key in ZMK Studio, save,
    press it. The pressed state flips once per press (pressing and holding the
    key must not flip repeatedly). Then reboot: the assignment and the state
    must both survive.
12. **BLE:** repeat step 4 with the keyboard connected over Bluetooth.
13. **Studio keymap / pairing preserved:** the Studio keymap that existed
    before flashing is still shown in ZMK Studio and the keyboard still
    reconnects to the paired hosts.
14. **Trackpad motion/scroll/tap:** moving, scrolling and tapping are
    unchanged. The swipe gesture bindings that contain GUI or Ctrl
    (`LC(LG(UP))`, …) still follow the exchange while it is on.

15. **Trackpad pinch (standard zoom fallback):** the default behaviour is the
    browser's normal page zoom. On macOS the chord is Command+=/-; on Windows
    it is Ctrl+=/-. The Ctrl/GUI swap selects the modifier, as before. If the
    optional host app from [HOST-APP.md](HOST-APP.md) is running it replaces
    the action per application; without it the standard zoom is the fallback.
    The pinch processor runs on the left (central) half, so only the left
    firmware needs updating for this change. The real Apple "smart zoom"
    gesture is not reproducible from a HID keyboard, even with a host app.
    Check the direction: fingers apart must zoom in, fingers together must
    zoom out. Before 1.7.1 both directions sent a bare `=`.

16. **Mod-Tap quick tap:** use the existing right-thumb Backspace Mod-Tap,
    without reassigning it. Open `tests/manual/key-hold-check.html` in a
    browser to see what the host receives.
    1. Short tap: one Backspace.
    2. Press and hold for a second: the modifier, no Backspace.
    3. Tap, release, press again at once and hold for a second: Backspace
       stays down and repeats until released.
    4. Tap, wait about half a second, press and hold: the modifier.
    5. Hold the key and press another key within 200 ms: modifier + key.
    Repeat 1 to 3 on a left-hand Mod-Tap. Compare read-only snapshots of every
    Studio layer before and after flashing; do not swap keys or reset settings.
17. **Ctrl/GUI state per device:** with two hosts paired (for example a Mac
    on Bluetooth profile 0 and a Windows PC on profile 1):
    1. Straight after the update, every device has the state the keyboard had
       before. Nothing changes until the toggle key is pressed.
    2. Select the Windows profile and press the toggle key once, so the
       exchange is off there.
    3. Select the Mac profile: the exchange is on again without touching the
       toggle key. Select the Windows profile: it is off again.
    4. Wait two seconds and power-cycle the keyboard. Both hosts still have
       their own state.
    5. With the left half on a USB cable, the USB host has its own state too.

18. **Smart zoom (macOS, with Toucan 2 Helper running):** on an endpoint
    whose Ctrl/GUI swap is on,
    1. two-finger double tap over a web page: the page zooms to the block
       under the pointer; another double tap zooms back.
    2. One two-finger tap: the context menu opens, a moment later than
       before.
    3. Switch to a Windows endpoint (swap off): a two-finger tap is an
       immediate right click and a double tap is two right clicks.
    4. The helper's menu counts the smart zooms it converted.

19. **Right half stays alive (1.10.0, after flashing the right half):**
    1. Keys of the right half, pointer, tap, two-finger scroll, pinch and the
       touch layer (layer 4 while a finger is on the trackpad) work as before.
    2. Over the following days of normal use: after a multi-finger gesture
       the touch layer goes off when the fingers are lifted, and the right
       half never has to be power-cycled. The hang was intermittent, so one
       good session does not prove its absence.
    3. Not covered by this version: lifting the fingers while layer 1 or 2 is
       held leaves the touch layer on until the trackpad is touched again.

If a check fails, capture the build directory's `zephyr/.config`,
`zephyr/zephyr.dts` and the serial log (`west build -t run` or
`zmk-usb-logging` snippet) and report it with the firmware hashes.

## 7. Rolling back

For a regression after flashing the right half with 1.10.0, flash the image
that was saved from its bootloader before the update (`CURRENT.UF2`), the
same way.

For a regression in smart zoom or the two-finger tap, flash the 1.7.1 central
UF2 (SHA-256 `895b60b3e6a70a11c33dd365aa7ac5b1592f41d398e6e65d1e634f060d905b6f`,
`git show v1.7.1:dist/toucan_left_zg_studio.uf2 > toucan_left_zg_studio.uf2`).

For a regression in the per-device Ctrl/GUI state or in pinch zoom, flash the 1.6.0 central UF2
(SHA-256 `44f445338a155e1e8862fbcf0f316c74cc27c9bcf4fc4292fd930331212a0116`,
`git show v1.6.0:dist/toucan_left_zg_studio.uf2 > toucan_left_zg_studio.uf2`).
It uses the single state the keyboard had before the update.

For a regression in Mod-Tap, flash the previous central UF2 (the build without
quick tap, SHA-256 `b2236663dd479980acbae3ae19032ec31603e55d255329b7b368dca06e9d36f4`),
not the stock Beekeeb image: stock firmware omits the other custom behaviors.
Keep the existing peripheral image. Do not flash `settings_reset`; Studio
keymaps, pairings and the persisted Ctrl/GUI setting must be retained.

## 8. Troubleshooting the build

* `ModuleNotFoundError: No module named 'pkg_resources'` while generating
  nanopb files: install `setuptools<81` in the venv.
* `cannot import name 'runtime_version' from 'google.protobuf'`: the Python
  `protobuf` version does not match the system `protoc` (Homebrew `protoc 36.2`
  corresponds to Python `protobuf 7.36.x`). Align them.
* `CMake Error: ... recursive 'source' of 'Kconfig.zephyr'`: the repository
  root was used as a west workspace top directory. Follow section 4.3 and keep
  the workspace separate from the module directory.
* `Invalid SHIELD`: the `zmk-rgbled-widget` module is missing from the
  workspace; re-run `west update`.
* ZMK Studio does not show the behavior: make sure the left half was built with
  the `studio-rpc-usb-uart` snippet and `CONFIG_ZMK_STUDIO=y`, and that the
  build in `docs/verification/verify-left.log` passes.

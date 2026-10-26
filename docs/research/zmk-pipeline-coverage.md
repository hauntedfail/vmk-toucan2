# ZMK v0.3 HID pipeline coverage and design verification for "Toggle Ctrl GUI"

Scope: verify (or correct) the proposed out-of-tree ZMK module design for the Beekeeb
Toucan2: a persistent Ctrl/GUI swap (QMK `CG_TOGG` equivalent) implemented by wrapping
`zmk_hid_get_keyboard_report()` / `zmk_hid_get_boot_report()` with the GNU linker
`--wrap`, plus a zero-argument ZMK Studio behaviour and settings persistence.

This document is source-reading evidence only. No firmware build was run (build
ownership stays with the Lead), therefore every statement about link-time behaviour is
marked as either *verified in source* or *unverified at build time* (§9).

Sibling document: `docs/research/layout-shift-compat.md` analyses the `zmk-layout-shift`
module as an alternative implementation. That document covers keycode-level swap
approaches; this one covers the final-report-level approach and the HID/settings/Studio
pipeline that any implementation has to satisfy.

## 0. Sources analysed

| Short name | Path | Revision |
| --- | --- | --- |
| ZMK | `/Users/vvx/toucan2-zmk-build/zmk-ws` | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` ("chore(main): release 0.3.0 (#2858)") |
| Zephyr | `/Users/vvx/toucan2-zmk-build/zmk-ws/zephyr` | `dacab4875df72109b96cc8977547a0dc04875bcd`, `VERSION` = 3.5.0; pinned as `v3.5.0+zmk-fixes` in `app/west.yml:8-10` |
| Toucan2 config repo (upstream) | `/Users/vvx/toucan2-zmk-build/reference/official` | `config/west.yml` pins `zmk` at `v0.3` |
| layout-shift module | `/Users/vvx/toucan2-zmk-build/reference/layout-shift` | used only as an integration/persistence precedent |
| Deliverable repo (draft module) | `toucan2-cg-toggle` | current working tree; the module files are assessed in §8.4 |
| QMK | GitHub raw at tag `0.23.0` | cited by URL in §2.4 and Appendix B |

ZMK file paths below are relative to `<ZMK>/app` (`src/...`, `include/...`,
`CMakeLists.txt`, `Kconfig`) and Zephyr paths are relative to `<Zephyr>`.

## 1. HID report send paths in ZMK v0.3

### 1.1 The three report objects and their getters

All keyboard HID state lives in one static object plus two derived buffers, in
`src/hid.c`:

- report-protocol keyboard report: `src/hid.c:14-16`,
  `struct zmk_hid_keyboard_report` = `{ uint8_t report_id; struct
  zmk_hid_keyboard_report_body body; }`, both `__packed`
  (`include/zmk/hid.h:287-290`); `report_id` is `0x01`
  (`include/zmk/hid.h:75`, `src/hid.c:16`).
- boot-protocol buffer: `src/hid.c:21-26`, only compiled under
  `CONFIG_ZMK_USB_BOOT`; `zmk_hid_boot_report_t` has **no report ID byte** — the
  modifiers byte is at offset 0 (`include/zmk/hid.h:258-275`).
- mouse report: `src/hid.c:28-34` under `CONFIG_ZMK_POINTING`; consumer report:
  `src/hid.c:18-19`. Neither carries modifier bits.

Getters (`src/hid.c:471-479`, declared `include/zmk/hid.h:383-391`):

```c
struct zmk_hid_keyboard_report *zmk_hid_get_keyboard_report(void) { return &keyboard_report; }
zmk_hid_boot_report_t *zmk_hid_get_boot_report(void);   /* only under CONFIG_ZMK_USB_BOOT */
```

`zmk_hid_get_keyboard_report()` is a non-static global function with exactly three
call sites in the whole ZMK v0.3 tree (Appendix A).

### 1.2 Endpoint layer (`src/endpoints.c`)

`zmk_endpoints_send_report(usage_page)` (`src/endpoints.c:189-202`) dispatches on the
usage page; `HID_USAGE_KEY` goes to `send_keyboard_report()` (`src/endpoints.c:121-153`).

- USB: calls `zmk_usb_hid_send_keyboard_report()` (`src/endpoints.c:125`) — *no report
  data at this layer*; the USB code reads the report itself.
- BLE: reads the report **at send time** and hands the body to HOG:

```c
struct zmk_hid_keyboard_report *keyboard_report = zmk_hid_get_keyboard_report();   // :138
int err = zmk_hog_send_keyboard_report(&keyboard_report->body);                     // :139
```

`zmk_endpoints_clear_current()` (`src/endpoints.c:332-341`) also goes through the same
two `send_report()` calls after clearing the report bodies, so an "all keys released"
report is produced through the getters as well.

`zmk_endpoints_send_report()` is declared public API in `include/zmk/endpoints.h:71`;
it is called from `hid_listener.c` (six places, `src/hid_listener.c:31,48,55,73,90,96`)
and from `src/endpoints.c:339-340`.

### 1.3 USB HID (`src/usb_hid.c`)

- One helper reads the report for **both** protocols
  (`src/usb_hid.c:50-61`):

```c
static uint8_t *get_keyboard_report(size_t *len) {
#if IS_ENABLED(CONFIG_ZMK_USB_BOOT)
    if (hid_protocol != HID_PROTOCOL_REPORT) {
        zmk_hid_boot_report_t *boot_report = zmk_hid_get_boot_report();   // :53
        *len = sizeof(*boot_report);
        return (uint8_t *)boot_report;
    }
#endif
    struct zmk_hid_keyboard_report *report = zmk_hid_get_keyboard_report(); // :58
    *len = sizeof(*report);
    return (uint8_t *)report;
}
```

- Notification (IN endpoint): `zmk_usb_hid_send_keyboard_report()`
  (`src/usb_hid.c:208-212`) → `get_keyboard_report()` → `zmk_usb_hid_send_report()`
  (`src/usb_hid.c:187-206`) → `hid_int_ep_write()` (`src/usb_hid.c:198`, the **only**
  call site of that API in ZMK).
- Control request `GET_REPORT` type INPUT, report ID keyboard
  (`src/usb_hid.c:89-96`) → `get_keyboard_report()` (`src/usb_hid.c:93`). Hosts that
  poll the report (early boot, some Android builds) read the same getter.
- Boot protocol: `hid_protocol` is tracked from the `SET_PROTOCOL` callback
  (`src/usb_hid.c:42-48`); the report body becomes the boot layout.
- Consumer/mouse: `src/usb_hid.c:214-223` / `226-236`; both refuse to send while in
  boot protocol (`:215-219`, `:227-231`) and carry no modifier bits.

### 1.4 HID over GATT (`src/hog.c`)

- Notification: `zmk_hog_send_keyboard_report()` (`src/hog.c:338-357`) copies the body
  **into a message queue at call time** (`k_msgq_put`, `src/hog.c:339`), and the work
  item notifies from the queue copy (`src/hog.c:310-336`, notify at `:325`). The body
  pointer from `endpoints.c:139` is therefore consumed (memcpy) before the sender
  returns.
- GATT read of the input report characteristic: `read_hids_input_report()`
  (`src/hog.c:115-120`) reads
  `&zmk_hid_get_keyboard_report()->body` and copies it out through
  `bt_gatt_attr_read()` at read time.

`bt_gatt_notify`/`bt_gatt_notify_cb` in `src/hog.c` (`:325`, `:377`, `:430`) are the
only notification calls for HID reports; the other `bt_gatt_notify` uses in
`src/split/bluetooth/*` belong to the split/BAS protocols, not HID.

### 1.5 Compile conditions: central vs peripheral (`CMakeLists.txt`)

`hid.c` and every behaviour source are compiled only on the central half:

```cmake
if ((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL)   # CMakeLists.txt:47
  target_sources(app PRIVATE src/hid.c)                        # :48
  ...
  target_sources(app PRIVATE src/endpoints.c)                  # :73
  target_sources(app PRIVATE src/hid_listener.c)               # :75
  target_sources(app PRIVATE src/keymap.c)                     # :76
  if (CONFIG_ZMK_BLE)
    target_sources(app PRIVATE src/hog.c)                      # :86
  endif()
endif()
```

Inside that block are all modifier-producing behaviours (`behavior_key_press.c:49`,
`behavior_hold_tap.c:51`, `behavior_sticky_key.c:52`, `behavior_caps_word.c:53`,
`behavior_key_repeat.c:54`, `behavior_macro.c:55`, `behavior_mod_morph.c:57`,
`combo.c:69`, `behavior_tap_dance.c:70`, `behavior_key_toggle.c:50`).

`usb_hid.c` sits outside that block but is guarded by `CONFIG_ZMK_USB`
(`CMakeLists.txt:102`), and `CONFIG_ZMK_USB` itself cannot be enabled on a split
peripheral:

```
config ZMK_USB                                                   # Kconfig:121
    depends on (!ZMK_SPLIT || (ZMK_SPLIT && ZMK_SPLIT_ROLE_CENTRAL))   # Kconfig:123
config ZMK_USB_BOOT ... depends on ZMK_USB                       # Kconfig:128-130
```

Consequences for the module:

- Any code that defines `__wrap_zmk_hid_get_keyboard_report()` and calls
  `__real_zmk_hid_get_keyboard_report()` **must be compiled central-only** (or
  non-split), otherwise the `__real` reference is undefined on the peripheral. The
  draft module already guards the file in `CMakeLists.txt` and repeats the guard in
  `src/cg_toggle_report.c`; validate that both stay in sync.
- The boot-report wrapper additionally needs `IS_ENABLED(CONFIG_ZMK_USB_BOOT)`
  because the type and the getter do not exist otherwise (`include/zmk/hid.h:258-275`,
  `:387`).
- A peripheral build never calls the getters, so a peripheral-side wrapper would be
  pointless even if it linked.

### 1.6 Send-path summary

| Emission | Code path | Reads report via | Covered by wrapping the getters? |
| --- | --- | --- | --- |
| USB IN report (report protocol) | `src/usb_hid.c:208-212` → `:50-61` → `:187-206` → `:198` | `zmk_hid_get_keyboard_report()` (`:58`) | yes |
| USB IN report (boot protocol) | same, branch `src/usb_hid.c:51-56` | `zmk_hid_get_boot_report()` (`:53`) | yes, if the boot getter is wrapped too |
| USB `GET_REPORT` INPUT (keyboard) | `src/usb_hid.c:89-96` → `get_keyboard_report()` | either getter | yes |
| BLE HOG notification | `src/endpoints.c:121-153` → `src/hog.c:338-357` → `:310-336` | `zmk_hid_get_keyboard_report()` (`src/endpoints.c:138`) | yes |
| BLE GATT read of input report | `src/hog.c:115-120` | `zmk_hid_get_keyboard_report()` (`:117`) | yes |
| Endpoint change clears keys | `src/endpoints.c:332-341` → `send_report()` | getters | yes (zeroed report, swap is a no-op) |
| Consumer report (USB/BLE) | `src/usb_hid.c:214-223`, `src/endpoints.c:155-187`, `src/hog.c:390-409` | `zmk_hid_get_consumer_report()` | not applicable, no modifier bits |
| Mouse report | `src/usb_hid.c:226-236`, `src/endpoints.c:204-238`, `src/hog.c:443-462` | `zmk_hid_get_mouse_report()` | not applicable, no modifier bits |
| LED/feature/output reports | `src/usb_hid.c:66-88`, `:122-176`, `src/hog.c:123-148`, `:186-219` | host→device direction | not applicable |

No other code in ZMK v0.3 writes to the USB IN endpoint or notifies the keyboard HID
characteristic (grep evidence in §10).

**Verdict on §1:** wrapping the getters is *sufficient* — every byte of every keyboard
HID report that leaves the firmware is read through them — and *necessary* in the
sense that they are the only choke point shared by USB notification, USB control reads
and BLE notification/read. An implementation that wrapped only the send functions
would miss the two read paths and would be unable to alter the USB send (that function
takes no report argument, `include/zmk/usb_hid.h:11`). It stays sufficient only while
ZMK keeps this pipeline (§4.8, maintenance risk).

## 2. Every Ctrl/GUI-producing input path and whether report-level swap covers it

### 2.1 How a modifier reaches the report

Two independent producer channels, both ending in the single modifier byte
`keyboard_report.body.modifiers`:

1. **Explicit modifiers** — `zmk_hid_register_mod(s)` /
   `zmk_hid_unregister_mod(s)` maintain `explicit_modifiers` and a press count, then
   recompute the byte through `SET_MODIFIERS` (`src/hid.c:36-49`, `:53-102`).
2. **Implicit modifiers** — `zmk_hid_implicit_modifiers_press/release()`
   (`src/hid.c:266-278`), merged in `SET_MODIFIERS` as
   `(explicit & ~masked) | implicit` (`src/hid.c:43-47`).

`SET_MODIFIERS` is the only writer of `keyboard_report.body.modifiers`; every caller
that mutates modifiers ends there. Nothing composes a keyboard report outside
`src/hid.c`.

Behaviours do not touch HID state directly. They raise
`zmk_keycode_state_changed`, which `src/hid_listener.c` consumes and translates into
`zmk_hid_press/release` plus explicit/implicit modifier updates
(`src/hid_listener.c:19-56`, `:58-97`). The only exception that mutates HID-adjacent
state itself is mod-morph (`zmk_hid_masked_modifiers_set`, see below).

### 2.2 Matrix

Answer column = "does swapping bits in the final keyboard report cover this path?".

| Input path (Toucan-relevant) | Where the modifier/keys come from | Evidence | Covered |
| --- | --- | --- | --- |
| `&kp LCTRL` / `&kp LGUI` / `&kp RCTL` / `&kp RGUI` | `zmk_hid_press()` sees usage 0xE0-0xE7 and routes to register/unregister mod (`src/hid.c:294-315`), explicit-modifier bit | `src/behaviors/behavior_key_press.c:43,49`; `src/hid_listener.c:39,44` | yes |
| `&kp LC(x)` / `&kp LG(x)` / `&kp LS(x)` embedded mods | `SELECT_MODS` bits travel in the event's `implicit_modifiers` and are merged by `SET_MODIFIERS` | `include/dt-bindings/zmk/modifiers.h:8-30`; `include/zmk/events/keycode_state_changed.h:24-42`; `src/hid_listener.c:45` | yes |
| Mod-tap / layer-tap / hold-tap hold (e.g. `&mt LCTRL A`) | hold binding is invoked with `zmk_behavior_invoke_binding()`; usually `&kp LCTRL` or `&kp LC(...)` | `src/behaviors/behavior_hold_tap.c:404-446` | yes |
| Sticky key (one-shot / sticky mods) | invokes its binding on press/release and re-raises captured keycode events | `src/behaviors/behavior_sticky_key.c:110-140`; listener `:240-350` | yes |
| Key toggle `&kt` | raises `zmk_keycode_state_changed` directly for the toggled keycode, including modifier keycodes | `src/behaviors/behavior_key_toggle.c:37-43` | yes |
| Macros (`&macro_*`, `bindings = <&kp ...>`) | macro queues behaviour bindings (`zmk_behavior_queue_add`) which are later invoked, so `&kp`/`&kt` produce keycode events | `src/behaviors/behavior_macro.c:163-214`; `include/zmk/behavior_queue.h` | yes |
| Combos | combo invokes its configured behaviour binding | `src/combo.c:293,306` | yes |
| Mod-morph | invokes binding + temporarily applies `masked_modifiers`, which filters the final byte | `src/behaviors/behavior_mod_morph.c:48-71`; `src/hid.c:41,43-47,280-292` | yes, with a semantic nuance in §3.3 |
| Caps-word | listener ORs `config->mods` into the event's `implicit_modifiers` before the key press reaches HID | `src/behaviors/behavior_caps_word.c:121-131,151-163` | yes |
| Key repeat | stores the complete `zmk_keycode_state_changed` (including implicit mods) and re-raises it | `src/behaviors/behavior_key_repeat.c:43-46,63,98` | yes |
| Tap dance | invokes its configured binding | `src/behaviors/behavior_tap_dance.c:122,136` | yes |
| Input processor `zmk,input-processor-behaviors` (Toucan `is_touching_processor`, `swipe_button_mapper`) | invokes the DT `bindings` (`&mo 4`, `&kp LC(LG(RIGHT))`, ...) via `zmk_behavior_invoke_binding()` | ZMK `src/pointing/input_processor_behaviors.c:32-63` (invoke at `:55`); Toucan bindings in `boards/shields/toucan/toucan.dtsi` (upstream repo) | yes |
| Input processor `zmk,input-processor-zoom` (`zip_zoom_mapper`, binding `&kp LG(MINUS)` / `&kp LG(EQUAL)`) | external module `beekeeb/zmk-input-zoom`; its DT contract is a list of behaviour bindings, so the only way it emits keys is through behaviour invocation → keycode events | Toucan `toucan.dtsi`; module source not fetched (see §9) | yes, by the same argument, source unverified |
| Pointing/mouse (`&mkp`, `&mmv`, `&msc`, trackpad movement) | writes only `mouse_report.body` | `src/pointing/input_listener.c:296-322`; `src/hid.c:374-469` | not applicable (mouse report has no modifier bits) |
| Consumer keys (`&kp C_VOL_UP`, ...) | consumer report; the keyboard report is only re-sent when explicit/implicit mods changed on the event | `src/hid_listener.c:46-53,88-95` | yes for the accompanying keyboard report |
| Sensor rotate, backlight, RGB, BT, outputs, reset, soft-off, studio-unlock | do not produce HID keyboard modifiers | `CMakeLists.txt:43-70,90-91` | not applicable |
| Direct `zmk_hid_*` calls from a third-party module | would still end in the same report and be covered **if** the emission uses the getters | Appendix A | yes for the getters; a module that writes its own HID endpoint would not be covered (none in v0.3) |

### 2.3 Notes

- The zoom/swipe gesture bindings in the Toucan2 shield are *hard-coded* chords
  (`&kp LG(MINUS)`, `&kp LC(LG(UP))`, `&kp LG(TAB)` under `TOUCAN_WIN_MODE`). Because
  the swap is applied to the final report, these gestures are swapped too: with the
  swap enabled, "zoom in" becomes Ctrl+`-` and the swipe shortcuts become
  Ctrl-based chords. This matches what QMK `CG_TOGG` does to any `LCTL`/`LGUI`
  modifier (§2.4), but it is a behavioural consequence the user must know about. The
  shield already anticipates this class of change with its compile-time
  `TOUCAN_WIN_MODE` switch.
- Because only the *wire* report is swapped, everything that inspects the logical
  state (`zmk_hid_get_explicit_mods()`, `zmk_hid_mod_is_pressed()`), including
  mod-morph triggers, caps-word, key-repeat and sticky-key modifier comparisons, keeps
  operating on the physical/logical modifiers. Press/release bookkeeping is therefore
  untouched and a toggle mid-press cannot strand a modifier.
- Mouse reports bypass the mechanism entirely; a host sees mouse buttons/movement
  unchanged. If a future requirement is "swap Ctrl in the mouse chord", that is not
  representable in the mouse report (chords are keyboard modifiers held at the same
  time, so they are already covered through the keyboard report).

### 2.4 QMK equivalence (§ requirement "QMK CG_TOGG equivalent")

QMK 0.23.0 implements `CG_TOGG` as follows (URLs in Appendix B):

- `quantum/process_keycode/process_magic.c:156-157`: `CG_TOGG`
  (`QK_MAGIC_TOGGLE_CTL_GUI`) flips `keymap_config.swap_lctl_lgui` and mirrors it into
  `swap_rctl_rgui`.
- `quantum/keycode_config.c:24-98`: `keycode_config()` remaps the *keycodes*
  `KC_LEFT_CTRL` ↔ `KC_LEFT_GUI` (lines 34-63) and `KC_RIGHT_CTRL` ↔ `KC_RIGHT_GUI`
  (lines 64-88) when those flags are set.
- `quantum/keycode_config.c:124-176`: `mod_config()` swaps the Ctrl/GUI *bits* inside
  the packed modifier set (lines 145-155). This is applied to implicit modifiers too:
  `quantum/keymap_common.c:86` wraps `QK_MODS_GET_MODS(keycode)` in `mod_config()`,
  and `:53` applies `keycode_config()` to every plain keycode.
- Persistence: `eeconfig_update_keymap()` (`process_magic.c:190`), i.e. EEPROM.

So QMK's effect is exactly "every Ctrl/GUI that this keyboard emits, from any source,
appears swapped on the wire, persistently", which is what the final-report swap
produces. It also means QMK is subject to the same chapter-and-verse consequence for
hard-coded chords (§2.3). The design is a faithful equivalent, not merely a lookalike.

## 3. Implicit modifiers (`LC()`/`LG()`/`LS()`) and masked modifiers

### 3.1 Storage

- Encoding: `MOD_LCTL 0x01`, `MOD_LSFT 0x02`, `MOD_LALT 0x04`, `MOD_LGUI 0x08`,
  `MOD_RCTL 0x10`, `MOD_RSFT 0x20`, `MOD_RALT 0x40`, `MOD_RGUI 0x80`
  (`include/dt-bindings/zmk/modifiers.h:8-15`); `APPLY_MODS`/`SELECT_MODS` pack them
  into bits 24-31 of a keycode (`:17-30`).
- Event split: a modifier *keycode* (usage 0xE0-0xE7, `include/zmk/keys.h:23-26`) puts
  its bits in `explicit_modifiers`, everything else with packed mods puts them in
  `implicit_modifiers` (`include/zmk/events/keycode_state_changed.h:24-48`).
- HID-side storage: three bytes, `implicit_modifiers`, `explicit_modifiers`,
  `masked_modifiers` (`src/hid.c:38-41`); the only derived value is
  `keyboard_report.body.modifiers`, computed by `SET_MODIFIERS`
  (`src/hid.c:43-47`) from all three.

### 3.2 Does report-bit swapping cover implicit modifiers?

Yes. At the moment any report is read (send, notify or host read), implicit modifiers
have already been folded into `keyboard_report.body.modifiers`
(`src/hid.c:43-47,266-278`), and there is no second place where a host-visible modifier
can hide: the HID report descriptor declares exactly one 8-bit variable field for usage
0xE0-0xE7 at the start of report ID 1
(`include/zmk/hid.h:104-117`), and the boot report's `modifiers` field is populated
from the same byte (`src/hid.c:126`, `:199`, `:218`). Swapping bits 0x01/0x08 and
0x10/0x80 of that byte therefore covers explicit and implicit modifiers identically.

Implicit modifiers do not need any special handling; a keycode-level implementation
would, which is one reason the report-level approach is smaller.

### 3.3 Masked modifiers (mod-morph) nuance

`masked_modifiers` removes bits from the explicit set before the implicit set is ORed
in (`src/hid.c:43-47`), and mod-morph sets/clears it around a morph
(`src/behaviors/behavior_mod_morph.c:48-49,71`). The swap is applied *after* that
computation, so:

- "Ctrl (masked) + key" with the swap enabled masks the logical `LCTL` bit, not the
  transmitted `LGUI` bit: if a mask of `LCTL` was meant to hide the Ctrl that the host
  receives, it will not. With swap off the behaviour is exactly as designed.
- Combinations where the mask and the swap touch different bits (e.g. mask `LSHFT`)
  behave as expected.

For the Toucan2 keymap this is theoretical (no mod-morph with Ctrl/GUI masks is used),
but it is worth a comment in the module because QMK's `mod_config()` runs *before* the
report is assembled, i.e. also after masking, so this is a genuine (if obscure)
difference in composition order.

## 4. Risks of `--wrap` on the two getters

### 4.1 Complete call-site list (ZMK v0.3)

`zmk_hid_get_keyboard_report()`:

| File:line | Use |
| --- | --- |
| `src/endpoints.c:138` | BLE notification path; body is memcpy'd into the HOG queue (`src/hog.c:339`) |
| `src/hog.c:117` | GATT read handler; copied out by `bt_gatt_attr_read()` |
| `src/usb_hid.c:58` | USB report-protocol notification and `GET_REPORT`; passed to `hid_int_ep_write()` |
| `include/zmk/hid.h:383` | public declaration (any future/out-of-tree caller is affected by the wrap too) |
| `src/hid.c:471` | definition |

`zmk_hid_get_boot_report()`:

| File:line | Use |
| --- | --- |
| `src/usb_hid.c:53` | boot-protocol notification and `GET_REPORT` |
| `include/zmk/hid.h:387` | declaration |
| `src/hid.c:121`, `src/hid.c:191` | two definitions, selected by `CONFIG_ZMK_HID_REPORT_TYPE_NKRO` / `_HKRO` |

No test, no documentation snippet and no other module in the tree calls either
function.

### 4.2 Pointer contract, constness, and writes through the pointer

- Both getters return **non-const** pointers to static storage. A wrapper must keep
  the same signature (return type and parameters) or the wrap is still applied but the
  compiler sees a different prototype in the wrapper TU; keep it identical to
  `include/zmk/hid.h:383-391`.
- **No caller writes through the returned pointer.** Evidence per call site:
  `src/endpoints.c:138-139` passes `&report->body` to a function that memcpy's it into
  a `k_msgq` (`src/hog.c:338-339`); `src/hog.c:117-119` passes it as the *source* of
  `bt_gatt_attr_read()`; `src/usb_hid.c:58-60` + `:210-211` passes it to
  `hid_int_ep_write()`, which copies into the USB endpoint (`src/usb_hid.c:187-198` →
  Zephyr `subsys/usb/device/class/hid/core.c:692-706` → `usb_write()` →
  `usb_dc_ep_write()`, `zephyr/subsys/usb/device/usb_device.c:1386-1403`).
  `src/usb_hid.c:93` passes the pointer out of a control-request callback, and the USB
  class copies it before returning to the host.
- Consequence: returning a pointer to a **static copy** is legal and sufficient. It is
  *not* legal to modify the real report in place and "restore" it later — callers read
  the buffer after the wrapper returns.

### 4.3 Report layout: report protocol vs boot protocol, HKRO vs NKRO

- Report protocol: `report_id` at offset 0, `modifiers` at offset 1
  (`include/zmk/hid.h:287-290`). This byte is what a wrapper must swap.
- Boot protocol: no report ID; `modifiers` at offset 0 (`include/zmk/hid.h:263-273`).
  A boot wrapper must **not** reuse the report-protocol pointer arithmetic.
- The draft implementation gets this right by copying different types
  (`src/cg_toggle_report.c` in this repository: `cg_toggle_keyboard_report` of type
  `struct zmk_hid_keyboard_report` vs `cg_toggle_boot_report` of type
  `zmk_hid_boot_report_t`).
- HKRO vs NKRO only changes the *keys* part of the body
  (`include/zmk/hid.h:277-285`); the modifiers byte is identical, so the swap is
  layout-independent. Toucan2 builds with ZMK v0.3 defaults: `HKRO` is the first
  choice entry with no `default` (`Kconfig:53-70`) and report size 6
  (`Kconfig.defaults:9-15`), i.e. 6KRO unless the user sets
  `CONFIG_ZMK_HID_REPORT_TYPE_NKRO=y`.
- Besides the report body, the HID report descriptor (`include/zmk/hid.h:104-256`) is
  sent to hosts as the report map; the swap does not need to (and must not) change it.

### 4.4 Boot report rollover and the aliasing trap

- When more than 6 keys are held in boot protocol, the getter returns a rollover
  report (modifiers + six `HID_ERROR_ROLLOVER` bytes): `src/hid.c:104-114`, used at
  `:121-124` and `:192-194`. A copy-and-swap wrapper preserves that payload; a wrapper
  that rebuilt the report could lose it.
- **Aliasing trap:** with `CONFIG_ZMK_HID_REPORT_TYPE_HKRO` and
  `CONFIG_ZMK_HID_KEYBOARD_REPORT_SIZE == HID_BOOT_KEY_LEN` (i.e. the default 6KRO)
  and `CONFIG_ZMK_USB_BOOT=y`, `zmk_hid_boot_report_t` is typedef'd to the keyboard
  body type (`include/zmk/hid.h:263-265`) and `zmk_hid_get_boot_report()` returns
  `&keyboard_report.body` (`src/hid.c:196-219`, `:218`). The boot report then aliases
  the live keyboard report: an in-place modifier swap would corrupt
  `keyboard_report.body.modifiers` and break logical bookkeeping (releases would
  operate on wrong bits). Copy first, swap the copy.
- In the Toucan2 shipping configuration `CONFIG_ZMK_USB_BOOT` is **not** set
  (default `n`, `Kconfig:128`, not overridden by the official `config/*.conf` or the
  shield), so the boot path does not exist in these images. Keep the wrapper and the
  `--wrap=zmk_hid_get_boot_report` flag conditional anyway; enabling boot support
  later must not silently lose the swap.

### 4.5 LTO and inlining

- Zephyr 3.5.0 (the pinned `v3.5.0+zmk-fixes`) has **no `CONFIG_LTO`** at all: a
  recursive grep for `config LTO` over the whole Zephyr tree returns no match, and
  ZMK's `Kconfig*` and board configs do not add `-flto`. Link-time inlining therefore
  cannot bypass the wrap in this stack (verified in source; unlike ZMK on newer
  Zephyr, where an LTO option exists).
- The getter is defined in `src/hid.c` and called from other translation units
  (`endpoints.c`, `hog.c`, `usb_hid.c`), so ordinary per-TU inlining cannot remove the
  symbol reference either.
- Residual risk: if the project ever compiles with global `-flto` (or a future Zephyr
  enables LTO), the getter could be inlined into its callers and `--wrap` would not
  intercept. Record the requirement "no LTO for this image" next to the wrap flags.

### 4.6 Threading and the static copy buffer

- Reports are produced on the behaviour/keymap work-queue context (all `&kp` paths go
  through `hid_listener` → `zmk_endpoints_send_report`), while a USB `GET_REPORT`
  control request runs on the USB device-stack thread
  (`src/usb_hid.c:63-120`). Both would call the same wrapper.
- A wrapper that fills one static copy per report type is therefore shared mutable
  state between those contexts. The windows are small (the pointer is consumed
  immediately: memcpy into the HOG queue, `bt_gatt_attr_read()`, or
  `usb_dc_ep_write()`), and `usb_write()` may `k_yield()` while retrying
  (`zephyr/subsys/usb/device/usb_device.c:1386-1403`), which is the widest window: the
  sending thread can be preempted after the wrapper filled the buffer.
- Consequence: worst case a single HID report is crossed with another report from the
  other context (same types, so no memory-safety issue, and the next event corrects
  it). This is acceptable for the feature but should be documented. Cheap hardening
  options: two alternating buffers guarded by a spinlock (makes the collision
  vanishingly rare), or re-copying inside `GET_REPORT` only, or leaving it as is.
  When the swap is disabled the wrapper returns the real pointer, so the exposure is
  zero in the default configuration.

### 4.7 Adding the wrap flags from a module (Zephyr 3.5 mechanism) — **verified**

The question was whether Zephyr 3.5's CMake offers `zephyr_ld_options()` /
`target_link_options` on `zephyr_interface` for module link flags. It does:

1. `zephyr_interface` is created in `<Zephyr>/CMakeLists.txt:105`
   (`add_library(zephyr_interface INTERFACE)`).
2. `zephyr_ld_options()` is defined in
   `<Zephyr>/cmake/modules/extensions.cmake:130-132` and forwards to
   `target_ld_options(zephyr_interface INTERFACE ...)`
   (`extensions.cmake:2051-2073`), which checks the flag and then does
   `target_link_libraries(zephyr_interface INTERFACE <flag>)` via
   `target_link_libraries_ifdef()` (`extensions.cmake:1714-1718`). The equivalent
   one-liner `zephyr_link_libraries(-Wl,--wrap=...)` is `extensions.cmake:110-112`.
3. The `app` library is created at `<Zephyr>/cmake/modules/kernel.cmake:211` and links
   `zephyr_interface` `PUBLIC` (`extensions.cmake:420-428`), so the flags propagate
   transitively to anything that links `app`.
4. `app` is in the global `ZEPHYR_LIBS` property and is explicitly kept there even
   when empty (`<Zephyr>/CMakeLists.txt:871-903`, special case `NOT ... STREQUAL app`
   at `:880`), and the link-stage executables link `${ZEPHYR_LIBS}` with
   `--whole-archive` (`<Zephyr>/cmake/linker/ld/target.cmake:122-141`, especially
   `:131-133`).
5. Module CMakeLists are `add_subdirectory()`ed from
   `<Zephyr>/CMakeLists.txt:609-622` (specifically `:620`), which happens *after*
   `kernel.cmake` created `app` (`kernel.cmake:208-214`) and *before* the link-stage
   executables are created (`CMakeLists.txt:1204`, `:1424`, `:1476`). A module can
   therefore still add sources to `app` and link flags to `zephyr_interface`, and both
   take effect for the final image.
6. The draft module's CMakeLists uses `zephyr_ld_options(-Wl,--wrap=...)` inside the
   central-only guard; that is the correct API and the correct scope.
   `target_link_options(app ...)` would **not** work: `app` is a static library with no
   link step of its own.
7. A module CMakeLists may also call `find_package(Zephyr)`/`project()` as the draft
   and the layout-shift module do: on re-entry `DEFINED ZEPHYR_BASE` short-circuits
   `ZephyrConfig.cmake:96-98` and `zephyr_default.cmake` is protected by
   `include_guard(GLOBAL)` (`cmake/modules/zephyr_default.cmake:8`), so it is a no-op.
   It is unnecessary, though, and could be dropped for clarity.

Note the silent-failure mode of `zephyr_ld_options()`: `target_ld_options()` adds the
flag only if its capability check succeeds (`extensions.cmake:2055-2067`); a failing
check drops the flag without an error. Verify the final link line (§10, step 5) instead
of trusting the configure step.

### 4.8 Failure modes to know about

| Failure | Symptom | Mitigation |
| --- | --- | --- |
| Wrap flag never reaches the link line | swap silently does nothing | grep the generated `build.ninja` for `--wrap=` (§10) |
| Real getter removed/renamed by a ZMK update | link error on `__real_...` (good, loud) — *if* the wrapper TU references `__real` unconditionally | keep `__real` references, do not hide them behind weak symbols |
| ZMK changes *which* function the senders call, leaving the old symbol in place | link succeeds, swap silently stops being applied | pin ZMK v0.3 (this project does) and add a boot-time or test-time assertion if CI allows |
| Wrapper compiled on peripheral build | undefined `__real_zmk_hid_get_keyboard_report` at link | central-only compile guard (§1.5) |
| Boot wrapper compiled without `CONFIG_ZMK_USB_BOOT` | `zmk_hid_boot_report_t` undeclared, or undefined `__real` | `#if IS_ENABLED(CONFIG_ZMK_USB_BOOT)` around type and body |
| LTO enabled later | wrap bypassed by inlining | document "no LTO" (§4.5) |

## 5. ZMK Studio behaviour registration and saved-keymap compatibility

### 5.1 Devicetree and metadata mechanics

- A behaviour is a Zephyr device whose DT node has a compatible bound to a
  `behavior_driver_api` and whose binding YAML includes the metadata definitions.
  Registration happens through `BEHAVIOR_DT_INST_DEFINE()`
  (`include/drivers/behavior.h:180-186`), which calls `DEVICE_DT_INST_DEFINE()` and
  also emits a `zmk_behavior_ref` iterable-section entry and (when
  `CONFIG_ZMK_BEHAVIOR_LOCAL_IDS`) a `zmk_behavior_local_id_map` entry
  (`include/drivers/behavior.h:111-158`).
- `display-name` comes from DT:
  `ZMK_BEHAVIOR_METADATA_INITIALIZER` sets
  `.display_name = DT_PROP_OR(node_id, display_name, DEVICE_DT_NAME(node_id))`
  (`include/drivers/behavior.h:124-137`); the `display-name` property is declared in
  `dts/bindings/behaviors/behavior-metadata.yaml`, which `zero_param.yaml` includes
  (ZMK `dts/bindings/behaviors/zero_param.yaml`).
- Zero-argument behaviour: `#binding-cells = <0>` in DT, and the driver sets
  `.get_parameter_metadata = zmk_behavior_get_empty_param_metadata`
  (`src/behavior.c:118-126`). `behavior_none.c` is the canonical example
  (`src/behaviors/behavior_none.c:26-34`); the layout-shift module's
  `behavior_layout_shift_toggle.c` shows the same in an out-of-tree module with
  `include: zero_param.yaml` in its YAML. Studio renders `sets_len == 0` as "no
  parameters" (`src/studio/behavior_subsystem.c:46-163`).
- Locality: `.locality = BEHAVIOR_LOCALITY_CENTRAL` is the explicit form of the
  default (`include/drivers/behavior.h:78-93`, dispatch in `src/behavior.c:86-116`);
  central is what a HID-affecting behaviour needs.
- **Behaviour identity for Studio is the device name.** The device name is
  `DT_PROP_OR(node_id, label, DT_NODE_FULL_NAME(node_id))`
  (`<Zephyr>/include/zephyr/device.h:145-146`). ZMK v0.3's built-in behaviours do not
  set `label` (e.g. `dts/behaviors/key_press.dtsi`), so names are the DT node names
  (`key_press`, ...). For the new module this means: **do not add a `label` property
  to the new nodes and do not rename the nodes later** — either would change the
  device name, hence the Studio local ID, and break Studio-stored bindings that
  reference it. `dts/cg_toggle.dtsi` in this repo has no `label`; keep it that way.

### 5.2 Local IDs and how they are persisted

The Studio RPC stack selects the relevant Kconfig automatically:
`CONFIG_ZMK_STUDIO_RPC` selects `ZMK_BEHAVIOR_METADATA`, `ZMK_BEHAVIOR_LOCAL_IDS`,
`ZMK_KEYMAP_SETTINGS_STORAGE` and `ZMK_KEYMAP_LAYER_REORDERING`
(`src/studio/Kconfig:32-48`). `ZMK_BEHAVIOR_LOCAL_ID_TYPE` is a choice whose first
entry is `..._SETTINGS_TABLE` with no `default` (`Kconfig.behaviors:18-42`), so the
settings-table scheme is used: IDs are persisted by *device name*.

Mechanics (`src/behavior.c:262-379`):

- `zmk_behavior_get_local_id(name)` / `zmk_behavior_find_behavior_name_from_local_id(id)`
  scan the `zmk_behavior_local_id_map` iterable section
  (`src/behavior.c:264-286`; section defined in `include/linker/zmk-behavior-local-id-map.ld`).
- Load: the `behavior` settings handler parses `behavior/local_id/<n>` whose value is
  the device name, matches it and records the largest ID
  (`src/behavior.c:300-342`).
- Commit (after settings load): every device that still has `local_id == 0` gets
  `++largest_local_id` and is written back as `behavior/local_id/<new id>`
  (`src/behavior.c:344-371`, `SETTINGS_STATIC_HANDLER_DEFINE` at `:370`).

Zephyr guarantees all `h_set` callbacks run before any `h_commit` for one load:
`settings_load_subtree()` loads every store entry and only then calls
`settings_commit_subtree()` (`<Zephyr>/subsys/settings/src/settings_store.c:42-62`;
commit implementation `<Zephyr>/subsys/settings/src/settings.c:232-246`). So the name→ID
mapping is complete before the keymap resolves names.

The keymap stores IDs, not names (`src/keymap.c:456-460`,
`struct zmk_behavior_binding_setting`), writes only the positions the user changed
(`src/keymap.c:461-537`, `LAYER_BINDING_SETTINGS_KEY "keymap/l/%d/%d"` at `:482`), and
resolves ID→name while loading with a commit-time retry (`src/keymap.c:894-910`,
`:931-953`).

### 5.3 What Studio sees

- `list_all_behaviors` returns only the local IDs
  (`src/studio/behavior_subsystem.c:19-42`).
- `get_behavior_details` resolves the ID to a device name, then sends the
  `display_name` from metadata plus the parameter metadata sets
  (`src/studio/behavior_subsystem.c:166-210`); the display name is encoded at `:155-163`.
- The Studio client builds its binding picker from the behaviour list and validates a
  chosen binding through `zmk_behavior_validate_binding()`
  (`src/studio/keymap_subsystem.c:129-170`; validation
  `src/behavior.c:212-259`, which for empty metadata accepts only
  `param1 == param2 == 0`).
- A zero-argument behaviour therefore appears as a zero-parameter entry under its
  `display-name`.

### 5.4 Conclusion: does adding three new behaviour nodes change existing saved Studio keymaps on first boot?

**No.** Reasoning, all source-verified:

1. Existing IDs are restored from settings by device name before anything new is
   assigned (`src/behavior.c:304-342`); the assignment loop only touches entries whose
   `local_id` is still 0 and starts from the largest ID found in settings
   (`src/behavior.c:344-355`).
2. New nodes (`cg_toggle`, `cg_toggle_on`, `cg_toggle_off`) have names not present in
   settings, so on the first boot after flashing they receive `largest + 1`,
   `largest + 2`, `largest + 3` and one settings entry each is written. No existing
   name↔ID pair changes.
3. Saved Studio keymaps are per-position deltas that reference IDs
   (`src/keymap.c:461-537`); their IDs still resolve to the same device names
   (§5.2). The DT default keymap is untouched because the module only adds nodes.
4. Nothing re-sorts or renumbers the ID table at boot. The `largest_local_id` counter
   is derived only from settings, never from link order, in the settings-table scheme.

Caveats to record:

- A **factory-fresh or settings-erased** keyboard has no saved IDs, so the very first
  boot assigns IDs in link order; adding nodes changes the numbering of that fresh
  assignment. This is harmless because there is no saved keymap yet. Do not "fix" it:
  reflashing with an erased settings partition while Studio keymaps exist does break
  them for any ZMK feature, not just this one.
- Do not flash a firmware *without* the module after Studio bindings reference the new
  behaviours: the orphaned `behavior/local_id/<n>` entries stay in flash and
  `largest_local_id` will not account for them (only matched names update it,
  `src/behavior.c:330-335`), so a later new behaviour could reuse the number. If the
  module is meant to be removed, erase settings.
- The Studio desktop/web client may cache the behaviour list per session; a page
  reload after flashing is a client-side concern (unverified here).
- The extra two nodes (on/off) are optional. They satisfy the requirement as written
  (the "Toggle Ctrl GUI" node is zero-argument and named exactly that) but they add
  two picker entries and two settings writes on first boot. Keep or drop by product
  decision; no technical risk either way.
- Pairing/BLE settings are untouched: the module adds only `cg_toggle/*`,
  `behavior/local_id/*` and (unchanged) keymap entries.

## 6. Settings and persistence

### 6.1 Boot order and handler registration

- `main()` calls `settings_subsys_init()` then `settings_load()` as the first thing it
  does (`src/main.c:22-28`); `settings_subsys_init()` registers the static handlers and
  initialises the NVS backend (`<Zephyr>/subsys/settings/src/settings_init.c:26-49`,
  registration in `settings.c:30-50`).
- `POST_KERNEL` device init (behaviour drivers) has already run at that point;
  `APPLICATION`-priority `SYS_INIT` hooks (work-item initialisation) run before
  `main()` as well, so a delayable save work item may be initialised in a `SYS_INIT`
  exactly as the draft and `src/backlight.c:79-104` do.
- The state must therefore be loaded through a `SETTINGS_STATIC_HANDLER_DEFINE`
  handler; otherwise the first report after boot could use the wrong default. The
  draft's handler `SETTINGS_STATIC_HANDLER_DEFINE(cg_toggle, "cg_toggle", ...)` with
  key `cg_toggle/enabled` follows `src/backlight.c:59-79` and
  `src/endpoints.c:240-266`.
- `CONFIG_SETTINGS` is present in the Toucan2 images: the board config sets
  `CONFIG_SETTINGS_NVS=y` (`app/boards/seeeduino_xiao_ble.conf`) and `ZMK_BLE` implies
  `SETTINGS` (`Kconfig:144-154`).

### 6.2 Deferred-save pattern and the 60-second debounce problem

The ZMK idiom is a delayable work item that writes the setting:
`src/backlight.c:81-84` (`backlight_save_work_handler` → `settings_save_one`)
re-armed with `K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE)` in
`src/backlight.c:103-113`; the same pattern is in `src/endpoints.c:36-49`, `src/ble.c:282`, `src/rgb_underglow.c:285`,
`src/ext_power_generic.c:52`.

`CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` defaults to **60000 ms** (`Kconfig:627-629`), and
the official Toucan2 configs do not override it. Interaction with a toggle key:

- Toggling and then resetting, power-cycling, pulling the battery, or soft-off within
  60 s loses the toggle. The image has `CONFIG_ZMK_SLEEP=y` with a 1-hour idle timeout,
  so normal idle sleep is not a problem, but an immediate reset after a toggle is.
- A toggle key is an infrequent, explicit user action; QMK writes the equivalent flag
  immediately (`eeconfig_update_keymap()`, QMK `process_magic.c:190`).
- ZMK already writes settings immediately on other explicit user actions: Studio's
  "save keymap" path calls `zmk_keymap_save_changes()` → `settings_save_one()`
  (`src/keymap.c:489-537`). So "persist immediately for an explicit action" is an
  established pattern, whereas the 60 s debounce exists to coalesce frequent
  state changes (BLE profile switches, endpoint preference, backlight).

Recommendation (a correction to the proposed design, not a blocker): keep the work
item, but do not copy the global 60 s debounce. Either save immediately from a
zero-delay work item (flash write happens off the key handler; one NVS write per
toggle), or use a module-local short delay (e.g. 250-1000 ms) that coalesces a burst of
rapid toggles while surviving an immediate power cycle. Do **not** lower
`CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` globally — that changes the flash-write frequency
of unrelated state (BLE, RGB, endpoint).

### 6.3 Flash-write concerns

- `settings_save_one()` synchronously writes through the NVS backend
  (`<Zephyr>/subsys/settings/src/settings_store.c:94-111`); an NVS append can trigger a
  page erase (~tens of ms on nRF52840) and blocks the calling thread. Doing it from a
  work item keeps it out of the HID path; doing it directly in the behaviour handler
  would delay the next key event.
- One write per toggle is trivial for flash endurance with NVS wear levelling; rapid
  toggling is what a debounce protects against.
- The state is meaningful only on the central half (only it emits HID). Both halves
  run the same module code if the nodes/overlay are present on both, so the peripheral
  may also load/save a value it never uses — harmless, but avoid making the
  peripheral's behaviour handler send reports (the draft's `CG_TOGGLE_CENTRAL_HID`
  guard in `src/cg_toggle.c` already handles this).

## 7. Devicetree and module integration

### 7.1 `zephyr/module.yml` settings that matter

The draft module declares (`zephyr/module.yml`):

```yaml
build:
  cmake: .
  kconfig: Kconfig
  settings:
    board_root: .
    dts_root: .
```

- `settings: dts_root: .` makes `<Zephyr>/scripts/zephyr_module.py` emit
  `"DTS_ROOT": "<module path>"` (`scripts/zephyr_module.py:270-284`), which
  `cmake/modules/zephyr_module.cmake:80-91` appends to `DTS_ROOT`
  (`list(APPEND ${key} ${value})` at `:88`).
- `cmake/modules/pre_dt.cmake:37-63` then adds the application dir, board dir, shield
  dirs and `ZEPHYR_BASE`, and `:65-83` builds the preprocessor include list from
  `<root>/include`, `<root>/include/zephyr`, `<root>/dts/common`, `<root>/dts/<arch>`
  and `<root>/dts` when those directories exist.
- Bindings directories come from `<root>/dts/bindings`
  (`cmake/modules/dts.cmake:190-208`), and the resulting include dirs are passed to the
  devicetree preprocessor (`dts.cmake:228-233`).

Therefore `#include <cg_toggle.dtsi>` in any DTS/overlay/keymap file resolves to
`<module>/dts/cg_toggle.dtsi`, and `dts/bindings/behaviors/zmk,behavior-cg-toggle.yaml`
is found for the compatible. This is the same mechanism the layout-shift module
documents (`#include <layout_shift.dtsi>` with `dts_root: .`).

`board_root: .` is needed only because this repository also carries the Toucan2 shield
(`boards/shields/toucan`, a fork of the upstream config repo); it makes the shield
discoverable when the repo is passed as `-DZMK_EXTRA_MODULES`.

### 7.2 Is `config/toucan.overlay` picked up for `toucan_left` / `toucan_right`? — **yes (verified by simulation)**

ZMK v0.3 resolves user-config overlays in
`app/keymap-module/modules/modules.cmake`:

- `KEYMAP_DIRS` gets the shield directory and the board directory
  (`:107-116`), and later `${ZMK_CONFIG}` is *prepended* (`:154-157`).
- Candidate shield names are derived by splitting the shield name on `_` (`:136-152`).
  Note the typo at `:138`: `if (DEFINED $SHIELD_DIR_${s})` — the `$` makes the
  condition false, so `shield_dir_name` is **not** recomputed per shield and keeps the
  last value from the loop at `:107-116`. For `toucan_left rgbled_adapter
  nice_view_gem` that value is `nice_view_gem`, so `toucan_left` contributes the
  candidate name `toucan`.
- Overlay candidates are built from `${shield_candidate_names} ${SHIELD_AS_LIST}`
  (`:159-172`): for each name `${ZMK_CONFIG}/<name>_<board>.overlay` then
  `${ZMK_CONFIG}/<name>.overlay`, followed by board-level
  `${ZMK_CONFIG}/<board>.overlay` and `${ZMK_CONFIG}/default.overlay` (`:175-181`).
  Only the **first existing** candidate is used (`:183-189`).
- Kconfig candidates are built the same way but *all* existing matches are applied
  (`:191-196`).

I reproduced the file's logic verbatim (lines 75-217 with fake roots, see §10) and got:

```
shield_candidate_names = toucan;rgbled;nice_view;nice
selected overlay       = <config>/toucan.overlay      # both for toucan_left and toucan_right builds
selected keymap        = <config>/toucan.keymap
selected conf          = <config>/toucan_left.conf or toucan_right.conf
```

So yes: `config/toucan.overlay` is selected for both halves, and `config/toucan.keymap`
is selected because the keymap prefix list includes the shield directory name `toucan`
(`:203-213`). `config/toucan_left.overlay` / `config/toucan_right.overlay` would also be
valid candidates (they come after `toucan.overlay`), and the `settings_reset` build
does **not** pick `toucan.overlay` (its candidates are `settings*` and
`default.overlay`).

**Fragility warning:** the `toucan` candidate only appears because of the typo at
`modules.cmake:138`. If ZMK fixes that line (or the project moves to a newer ZMK where
the candidate logic is correct), `config/toucan.overlay` would **no longer be picked**
(simulated: candidates become `rgbled;nice_view;nice`, and `toucan_left.overlay` is
selected instead). Since the project pins ZMK v0.3 this is not a current defect, but
the robust variants are:

1. include the module dtsi from `config/toucan.keymap` (keymap selection does not
   depend on the typo; layout-shift uses exactly this pattern), or
2. add both `config/toucan_left.overlay` and `config/toucan_right.overlay`, or
3. accept the v0.3 dependency and re-verify on any ZMK bump.

Also note that the *behaviour nodes must exist in both halves' devicetrees* if the
shared keymap ever binds one of them (`config/toucan.keymap` is compiled for both
builds); the current overlay-in-both-halves approach satisfies that. HID/report code
stays central-only (§1.5) — the node existing on the peripheral with no driver is
legal and harmless because a peripheral never invokes keymap behaviours.

### 7.3 Example-fidelity check against the upstream repo

- The official repo is a ZMK module (`zephyr/module.yml` with `board_root: .`) and its
  CI builds with `-DZMK_CONFIG=<repo>/config -DZMK_EXTRA_MODULES='<repo>'`
  (`zmkfirmware/zmk/.github/workflows/build-user-config.yml@v0.3`, "West Build" step).
  The deliverable `scripts/build.sh` performs the equivalent local invocation with
  `-DZMK_CONFIG=<repo>/config -DZMK_EXTRA_MODULES=<repo>`.
- The draft fork keeps `boards/shields/toucan` and `config/*` and adds `dts/`, `src/`,
  `Kconfig`, `zephyr/module.yml`, so it plays the same role as the upstream repo plus
  the module. It must be the *only* provider of the `toucan` shield in a build — do not
  pass both the upstream repo and this fork as extra modules, because both define the
  same shield names and overlay files (`boards/shields/toucan` is byte-identical to the
  upstream copy), which at best duplicates provide entries.

## 8. Assessment, corrections and risks

### 8.1 Verdict on the proposed design

The design is sound and I found **no blocking correctness problem** in the
getter-wrapping approach, the Studio registration, the ID-stability argument or the
module integration. The final-report swap is the right layer for a global Ctrl/GUI
swap: it is the only choke point shared by USB notification, USB `GET_REPORT`, BLE
notification and BLE GATT reads, and it covers every modifier producer because they all
funnel through `keyboard_report.body.modifiers` (§1, §2, §3).

The draft implementation in this repository already matches the verified design,
including the boot-report type separation, the central-only compile guards, and the
`zephyr_ld_options()` API. The items below are refinements and documentation
requirements, not redesigns.

### 8.2 Corrections to the design as stated in the brief

1. **(c) `config/toucan.overlay` is valid today, but only because of a ZMK v0.3
   quirk** (`modules.cmake:138`). Verified by reproducing the selection logic. Record
   the dependency (or switch to including the dtsi from `config/toucan.keymap` /
   per-half overlays) — see §7.2.
2. **(b) `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` is 60 s by default**, so a toggle is not
   durable until 60 s have passed. A toggle is an explicit, rare action; persist it
   promptly (immediate or short module-local delay) instead of using the global
   debounce, or the "persistent" requirement is only satisfied after a minute. This is
   the most user-visible gap in the proposed design (§6.2).
3. **(a) The boot-report wrap is only needed with `CONFIG_ZMK_USB_BOOT`**, which is off
   in the Toucan2 builds; keep both the wrapper body and the flag conditional so a
   later boot-protocol enablement cannot silently lose the swap (§4.4). The current
   draft increments the flag unconditionally but guards the body — harmless, worth
   tidying.
4. **`display-name` alone is not the Studio identity**: the device name (DT node name,
   because no `label`) is what the local ID binds to. Document "never add `label`,
   never rename the nodes" (§5.1).
5. **QMK-equivalence caveat**: because the swap is global, the Toucan2's hard-coded
   trackpad gesture chords (`&kp LG(MINUS)` zoom, `&kp LC(LG(...))` swipes) are
   swapped as well. That is what QMK's `CG_TOGG` does too (§2.4), but it must be a
   stated behaviour of the feature, not a surprise.
6. **`zephyr_ld_options()` can drop the flags silently** if its capability check
   fails; the build procedure must verify the link line contains
   `-Wl,--wrap=zmk_hid_get_keyboard_report` (§4.7, §10).

### 8.3 Top risks (ranked)

| # | Risk | Severity | Mitigation |
| --- | --- | --- | --- |
| 1 | Toggle state lost on reset/power-off inside the 60 s debounce window | user-visible, medium | short/immediate save (§6.2) |
| 2 | `--wrap` flag silently absent from the link, feature silently dead | medium, hard to notice | verify `build.ninja`; add a note/test (§4.7, §4.8) |
| 3 | Future ZMK change moves report emission off the getters | medium, maintenance | pin v0.3; re-verify on upgrade |
| 4 | Shared static copy buffer races with `GET_REPORT` on the USB thread | low, one crossed report at worst | optional double buffer/spinlock (§4.6) |
| 5 | Mod-morph `masked_modifiers` composes before the swap (hidden-bit edge case) | low, theoretical for this keymap | document (§3.3) |
| 6 | Orphaned behaviour IDs after removing the module later | low | erase settings if removing (§5.4) |
| 7 | `config/toucan.overlay` stops being picked after a ZMK upgrade | low (pinned v0.3) | §7.2 variants |
| 8 | Studio client behaviour-list cache after firmware flash | cosmetic | reload Studio page (unverified, §9) |

### 8.4 What already looks right in the working tree

- Getter wrap returns a copy; the real report is never mutated, so press/release
  bookkeeping cannot be broken by a mid-press toggle.
- Boot report uses `zmk_hid_boot_report_t` and its own buffer (no report-ID offset
  confusion, no aliasing corruption when HKRO 6KRO + USB boot are both enabled).
- Report wrapper is compiled only for the central/non-split build, matching
  `CMakeLists.txt:47-48`.
- `zephyr_ld_options(-Wl,--wrap=...)` is the correct Zephyr 3.5 API.
- The behaviour driver sets `.locality = BEHAVIOR_LOCALITY_CENTRAL`,
  `.get_parameter_metadata = zmk_behavior_get_empty_param_metadata`, uses
  `zero_param.yaml` and a `display-name`, and emits nothing on press (so exactly one
  state change per physical press).
- Persistence uses `SETTINGS_STATIC_HANDLER_DEFINE` + delayable work item, modelled on
  `backlight.c`.
- The overlay adds the nodes without touching any keymap binding, so Studio-stored
  keymaps are unaffected.

## 9. Unverified assumptions

Kept separate because they could not be proven by source reading in this session:

1. **`--wrap` actually intercepting in the produced image.** Not built here. All
   pieces of the CMake/link chain are verified in Zephyr 3.5 source (§4.7), but the
   final link line, and therefore the feature, must be checked in a real build (§10).
   Also assumes GNU ld (or LLD) with `--wrap` support; Zephyr SDK nRF builds default to
   GNU ld, and Zephyr 3.5 itself does not use `--wrap` anywhere (no conflict expected).
2. **beekeeb `zmk-input-zoom` internals.** The module was not fetched in this
   workspace; only its DT usage in the Toucan2 shield was read. Its `bindings` are
   `&kp` behaviours, and any behaviour invocation ends in `zmk_keycode_state_changed`
   → the report swap covers it, unless the module bypasses ZMK's behaviour API and
   writes HID directly (no evidence either way).
3. **beekeeb `zmk_driver_azoteq` internals.** Not needed for modifier coverage: the
   trackpad emits input events; modifier-bearing output only occurs via the input
   processors' `&kp` bindings.
4. **Studio client behaviour.** The web/desktop client is not available here; the
   claims about the picker are derived from the firmware-side RPC encoders (§5.3).
   "Reload the Studio page after flashing" is advice, not verified behaviour.
5. **The Lead's build environment.** Source analysis assumes ZMK v0.3 + Zephyr
   `v3.5.0+zmk-fixes` as in `app/west.yml`, and the local invocation shape from
   `scripts/build.sh`. Neither the build nor flashing was executed here.
6. **CMake simulation of `modules.cmake`.** The candidate-selection result (§7.2) comes
   from running the file's verbatim logic (lines 75-217) under CMake script mode with
   fake directories. It reproduces the upstream repo's observable behaviour
   (`config/toucan.keymap` chosen, per-half `.conf` chosen), but it is a simulation,
   not a ZMK build.
7. **QMK semantics** are taken from qmk_firmware tag `0.23.0` sources (URLs in
   Appendix B); the current QMK master may differ.
8. **ZMK's `docs/` claims** were not consulted as authority; every statement is backed
   by source lines instead.

## 10. Reproduction commands

All commands are read-only. `<ZMK>` = `/Users/vvx/toucan2-zmk-build/zmk-ws`,
`<Zephyr>` = `<ZMK>/zephyr`, `<REPO>` =
`/Users/vvx/Documents/deepseek-harness/default-workspace/toucan2-cg-toggle`.

```sh
# 1. Revisions
git -C <ZMK> log -1 --format='%H %s'                     # edf5c081… release 0.3.0
cat <Zephyr>/VERSION                                     # 3.5.0
git -C <Zephyr> log -1 --format='%H %s'                  # dacab4875…
grep -n "revision: v3.5.0+zmk-fixes" <ZMK>/app/west.yml

# 2. Complete call-site list of the two wrapped symbols
grep -rn "zmk_hid_get_keyboard_report\|zmk_hid_get_boot_report" <ZMK>/app

# 3. Only writer of the modifier byte / all direct HID mutations
grep -rn "keyboard_report.body.modifiers" <ZMK>/app/src/hid.c
grep -rn "zmk_hid_\(press\|release\|register\|unregister\|implicit\|masked\|keyboard_clear\|mouse\|consumer\)" \
  <ZMK>/app/src --include=*.c | grep -v 'src/hid.c'

# 4. Central/peripheral compile conditions
grep -n "CONFIG_ZMK_SPLIT\|target_sources" <ZMK>/app/CMakeLists.txt
grep -n "config ZMK_USB\|depends on (!ZMK_SPLIT" <ZMK>/app/Kconfig

# 5. Verify the wrap flag really reached the link line (run after a build; build owned by Lead)
grep -n -- "--wrap=zmk_hid_get_keyboard_report" <build-dir>/build.ninja
grep -n -- "--wrap=zmk_hid_get_boot_report"     <build-dir>/build.ninja
# The flag should appear on the linker command for zephyr_pre0.elf and zephyr.elf.

# 6. Zephyr 3.5 link-flag plumbing
sed -n '100,135p' <Zephyr>/cmake/modules/extensions.cmake          # zephyr_ld_options
sed -n '2045,2075p' <Zephyr>/cmake/modules/extensions.cmake        # target_ld_options
sed -n '415,430p' <Zephyr>/cmake/modules/extensions.cmake          # app links zephyr_interface
sed -n '605,625p' <Zephyr>/CMakeLists.txt                          # module add_subdirectory
sed -n '120,145p' <Zephyr>/cmake/linker/ld/target.cmake            # whole-archive ZEPHYR_LIBS

# 7. No LTO in this Zephyr
grep -rn "config LTO" <Zephyr> --include=Kconfig* | head    # no output

# 8. Suite of config-overlay/keymap selection (faithful re-run of modules.cmake lines 75-217)
sed -n '75,217p' <ZMK>/app/keymap-module/modules/modules.cmake > /tmp/body.cmake
# plus a small harness that sets BOARD, SHIELD, BOARD_ROOT, ZMK_CONFIG and includes /tmp/body.cmake
# (the harness used here created fake boards/shields and config directories and printed
#  shield_candidate_names, shield_dts_files and KEYMAP_FILE)

# 9. Settings ordering
sed -n '40,62p' <Zephyr>/subsys/settings/src/settings_store.c    # load then commit
sed -n '230,250p' <Zephyr>/subsys/settings/src/settings.c        # commit iteration
sed -n '300,372p' <ZMK>/app/src/behavior.c                       # settings-table local IDs

# 10. Studio path
sed -n '19,42p;150,210p' <ZMK>/app/src/studio/behavior_subsystem.c
sed -n '32,52p' <ZMK>/app/src/studio/Kconfig

# 11. Device name / behaviour identity
sed -n '140,150p' <Zephyr>/include/zephyr/device.h
sed -n '120,190p' <ZMK>/app/include/drivers/behavior.h
grep -n "label" <ZMK>/app/dts/behaviors.dtsi <ZMK>/app/dts/behaviors/key_press.dtsi

# 12. Persistence
sed -n '22,28p' <ZMK>/app/src/main.c
sed -n '100,140p' <ZMK>/app/src/backlight.c
grep -n "ZMK_SETTINGS_SAVE_DEBOUNCE" -A 3 <ZMK>/app/Kconfig

# 13. Deliverable repo state
find <REPO> -path <REPO>/.git -prune -o -type f -print
```

## Appendix A — full call-site list of the wrapped symbols in ZMK v0.3

```
<ZMK>/app/include/zmk/hid.h:383   struct zmk_hid_keyboard_report *zmk_hid_get_keyboard_report(void);
<ZMK>/app/include/zmk/hid.h:387   zmk_hid_boot_report_t *zmk_hid_get_boot_report();      (CONFIG_ZMK_USB_BOOT)
<ZMK>/app/src/hid.c:471           struct zmk_hid_keyboard_report *zmk_hid_get_keyboard_report(void) { ... }
<ZMK>/app/src/hid.c:121           zmk_hid_boot_report_t *zmk_hid_get_boot_report(void)  (NKRO + USB_BOOT)
<ZMK>/app/src/hid.c:191           zmk_hid_boot_report_t *zmk_hid_get_boot_report(void)  (HKRO + USB_BOOT)
<ZMK>/app/src/hid.c:218             └─ returns &keyboard_report.body  (HKRO 6KRO aliasing case)
<ZMK>/app/src/endpoints.c:138     caller (BLE notify)
<ZMK>/app/src/hog.c:117           caller (BLE GATT read)
<ZMK>/app/src/usb_hid.c:58        caller (USB notify + GET_REPORT, report protocol)
<ZMK>/app/src/usb_hid.c:53        caller (USB notify + GET_REPORT, boot protocol)
```

## Appendix B — QMK `CG_TOGG` evidence

- https://github.com/qmk/qmk_firmware/blob/0.23.0/quantum/process_keycode/process_magic.c
  — `case QK_MAGIC_TOGGLE_CTL_GUI:` at line 155, flags set at 156-157, persisted with
  `eeconfig_update_keymap()` at line 190.
- https://github.com/qmk/qmk_firmware/blob/0.23.0/quantum/keycode_config.c
  — `keycode_config()` at line 24, Ctrl/GUI keycode remap at 34-88, `mod_config()` at
  line 124, Ctrl/GUI bit swap at 145-155.
- https://github.com/qmk/qmk_firmware/blob/0.23.0/quantum/keymap_common.c
  — `keycode_config()` applied to every keycode at line 53, `mod_config()` applied to
  implicit mods at line 86.
- https://docs.qmk.fm/keycodes_magic — `CG_TOGG` = `QK_MAGIC_TOGGLE_CTL_GUI`,
  "Toggle Control and GUI swap on both sides".

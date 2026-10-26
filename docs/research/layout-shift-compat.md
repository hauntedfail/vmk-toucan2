# zmk-layout-shift vs ZMK v0.3 — compatibility, coverage and replacement analysis

Research for the Toucan2 "Toggle Ctrl GUI" (QMK `CG_TOGG`) feature.
The question is whether [kot149/zmk-layout-shift](https://github.com/kot149/zmk-layout-shift)
can be adopted as-is, patched minimally, or replaced by an own module.

- Analysis date: 2026-10-26 (GitHub API + local clones below).
- Evidence is `file:line` from the exact revisions in §1. Paths are relative to
  each repository root; abbreviations are defined in §1.1.
- **No firmware build or `native_posix_64` test was run** (the Lead owns the build
  environment). Compile conclusions are static API comparison; DTS merge/masking
  and `/omit-if-no-ref/` claims were verified with `clang -E` + `dtc 1.8.1` and
  cross-checked against Zephyr's own `dtlib` implementation (§3.2, §7.3).
  Predictions that need a build are marked **[UNVERIFIED]**.

---

## 0. Conclusion (short version)

1. **Unmodified build on ZMK v0.3: expected to compile.** Every ZMK/Zephyr API the
   module uses exists at `edf5c081` (v0.3) with identical signatures; the API files
   the module depends on are byte-identical between v0.3 and the commit the module
   CI pins (`abb64ba3`, v0.3+40), and both use Zephyr `v3.5.0+zmk-fixes`. The
   module's own CI is green on exactly the current code state (§1.3, §2).
2. **Adopt as-is: NO.** The shipped `dts/layout_shift_kp_override.dtsi` redefines
   `&kp` *with a `label` property*, and ZMK derives the behavior's device name
   (and therefore its ZMK Studio local ID) from `DT_PROP_OR(node, label, ...)`.
   Adopting it changes the `&kp` behavior identity from `key_press` to
   `LAYOUT_SHIFT_KEY_PRESS`, which breaks already-saved ZMK Studio keymaps
   (§3.4). This is exactly the risk the requirements forbid. The override path is
   also completely untested by the module's test suite (§1.3).
3. **Minimal patch is viable** if the module is to be used: ~1 line in
   `dts/layout_shift_kp_override.dtsi` (drop the `label`) **plus** a small C change
   to stop hard-coding driver instance 0 (because after dropping the label the two
   `zmk,behavior-layout-shift-key-press` nodes have different names and only one
   gets a device); total ≈10–15 lines + one new test (§6.2).
4. **Config-only overlay is a zero-C-change alternative**: do not include
   `layout_shift.dtsi`; include only `layout_shift_maps.dtsi`, re-open `&kp` with
   `&kp { compatible = "zmk,behavior-layout-shift-key-press"; };` and define
   `toggle_ctrl_gui`-style zero-arg toggle node in our own `.dtsi`. This preserves
   `&kp` identity (`key_press`), `#binding-cells = <1>` and the HID-usage parameter
   metadata, so saved Studio keymaps keep resolving. Verified by DTS parse; it
   relies on an implicit "exactly one node with this compatible" contract, so the
   module must be pinned by SHA (§6.2).
5. **Own module: the cleanest route** for the stated requirements (identity-safe
   by construction, no external fork, full control over mid-press/persistence
   semantics), at the cost of writing the map/persistence/toggle plumbing. The
   requirement "zero-argument behavior named *Toggle Ctrl GUI*, selectable in ZMK
   Studio" is obtainable from the module **without any C change** via a
   config-defined DT node (§3.5), so that specific requirement is not the deciding
   factor; identity and untested-path risk are.
6. Coverage caveat that matters for `CG_TOGG`: the transformation only applies to
   keycodes routed through `&kpls` / an overridden `&kp`. `&kt` (key toggle) and
   `&key_repeat` raise/serve keycode events directly and are **not** transformed;
   `&mkp` is not a keycode path. Everything else used on a Toucan2 (plain `&kp`,
   mod-tap/layer-tap hold+tap, sticky key, macros, combos, mod-morphs, tap-dance,
   embedded `LC()/LG()/LS()` mods, trackpad input-processor `&kp` bindings) is
   covered **when `&kp` is overridden**, because those behaviors all invoke `&kp`
   bindings (§4).

---

## 1. Exact revisions analysed

### 1.1 Repository abbreviations

| Abbrev | Source | Revision | Date |
|---|---|---|---|
| MOD | `kot149/zmk-layout-shift` (local read-only clone `/Users/vvx/toucan2-zmk-build/reference/layout-shift`) | `c242c13c9c5a6100b3980b8c725c734c368670de` (branch `v2`, no tags) | 2026-10-19 |
| ZMK | `zmkfirmware/zmk` tag **v0.3** (`/Users/vvx/toucan2-zmk-build/zmk-ws/app`) | `edf5c0814fd3ea202e43aad2d68fd32e882a518c` (`git tag --points-at` = `v0.3`, `v0.3.0`) | 2025-08-01 |
| ZEPHYR | `zmkfirmware/zephyr` `v3.5.0+zmk-fixes` (local clone `/Users/vvx/toucan2-zmk-build/zmk-ws/zephyr`) | `dacab4875df72109b96cc8977547a0dc04875bcd`, `VERSION` = 3.5.0 | 2025-08-18 |
| TOUCAN | `beekeeb/zmk-keyboard-toucan2` (official repo clone) | `6882c95bec5be89988e90feb621f78a7511e9ed7` | 2026-07-28 |
| MODCI | ZMK commit pinned by MOD's CI | `abb64ba316c29caddc49727ca2cac2f0ed5970c7` = `v0.3-40-gabb64ba3` | 2025-12-07 |

Evidence:

```
$ cd /Users/vvx/toucan2-zmk-build/reference/layout-shift && git log -1 --format='%H %ci %s'
c242c13c9c5a6100b3980b8c725c734c368670de 2026-10-19 20:25:46 +0900 chore: remove cursor rule
$ git branch -a        # * v2 ; remotes/origin/{v1,v2,v2-performance-optimizations}
$ git tag              # (no tags)
$ cd /Users/vvx/toucan2-zmk-build/zmk-ws && git log -1 --format='%H %ci %s'
edf5c0814fd3ea202e43aad2d68fd32e882a518c 2025-08-01 18:44:20 -0400 chore(main): release 0.3.0 (#2858)
$ git tag --points-at edf5c081   # v0.3.0 / v0.3
$ cd /Users/vvx/toucan2-zmk-build/zmk-ws/zephyr && git log -1 --format='%H %ci %s' && cat VERSION
dacab4875df72109b96cc8977547a0dc04875bcd 2025-08-18 17:00:02 -0600 scripts: check_init_priorities: drop recursive child parsing
VERSION_MAJOR = 3 / VERSION_MINOR = 5 / PATCHLEVEL = 0
$ cd /Users/vvx/toucan2-zmk-build/reference/official && git log -1 --format='%H %ci %s'
6882c95bec5be89988e90feb621f78a7511e9ed7 2026-07-28 16:53:17 +0800 Update README
```

### 1.2 Version relations that matter

- ZMK v0.3 pins Zephyr `v3.5.0+zmk-fixes` (`ZMKREPO/app/west.yml:8-10`). The local
  ZEPHYR checkout is the manifest revision (`dacab48`), `VERSION` 3.5.0.
- MODCI is **40 commits after v0.3**, but its `app/west.yml` still pins
  `v3.5.0+zmk-fixes` (`git show abb64ba3:app/west.yml` lines 8-10), so MOD's CI
  and ZMK v0.3 are built against the same Zephyr generation.
- Diff of every file that defines the APIs MOD uses, v0.3 → MODCI:

  ```
  $ git diff --stat edf5c081 abb64ba3 -- \
      app/include/zmk/hid.h app/include/drivers/behavior.h app/include/zmk/behavior.h \
      app/include/zmk/events/keycode_state_changed.h app/include/dt-bindings/zmk/modifiers.h \
      app/src/behaviors/behavior_key_press.c app/Kconfig.behaviors \
      app/dts/bindings/behaviors/ app/dts/behaviors/
   app/dts/behaviors/to_layer.dtsi                              | 1 +
   app/dts/behaviors/toggle_layer.dtsi                          | 1 +
   app/dts/bindings/behaviors/zmk,behavior-momentary-layer.yaml | 5 +++++
   app/dts/bindings/behaviors/zmk,behavior-to-layer.yaml        | 5 +++++
   app/dts/bindings/behaviors/zmk,behavior-toggle-layer.yaml    | 4 +++-
   5 files changed, 15 insertions(+)
  ```

  i.e. **none** of the headers/drivers/bindings MOD depends on changed between the
  v0.3 tag and the commit its CI builds against (the 5 changed files are the
  unrelated "lock layer" feature).

### 1.3 What the module itself says about the ZMK version it targets

- `MOD/.github/workflows/test.yml:23-24` — CI env: `ZMK_REF: abb64ba316c29caddc49727ca2cac2f0ed5970c7`.
- `MOD/.github/workflows/test.yml:46-47` — container image `docker.io/zmkfirmware/zmk-build-arm:3.5`
  (Zephyr 3.5 toolchain, consistent with `v3.5.0+zmk-fixes`).
- `MOD/README.md:60-67` — the documented `west.yml` snippet uses `zmk revision: main`
  (not a tag), and `revision: v2` for the module itself. So upstream targets
  **ZMK main**, with CI pinned 40 commits past v0.3.
- There are no tags/releases; pinning requires a SHA (`c242c13…`).
- CI status (GitHub API): the last run that was triggered by code/dts/test changes
  is run #18, `success`, head `d569297f5776c6a38fc715aa81a11b13fab14a2b`
  (2026-09-12, https://github.com/kot149/zmk-layout-shift/actions/runs/34684045396).
  The 3 commits after it (`d569297..c242c13`) touch **no** `src/`, `dts/`, `tests/`,
  `CMakeLists.txt`, `Kconfig`, `zephyr/module.yml`:

  ```
  $ git log --oneline d569297..HEAD -- src dts tests CMakeLists.txt Kconfig zephyr/module.yml
  (empty)
  ```

  So CI green covers the current code state (docs/chore commits are path-filtered out
  by `test.yml:3-21`).
- Test coverage of the two integration modes: 16 `native_posix_64` tests all include
  `<layout_shift.dtsi>` (non-override `&kpls` mode). **No test includes
  `layout_shift_kp_override.dtsi`**:

  ```
  $ grep -rln "kp_override\|original_key_press" tests/
  (no matches)
  $ grep -rh "#include" tests/*/*/native_posix_64.keymap | sort | uniq -c
       16 #include <layout_shift.dtsi>
       ...
  ```

---

## 2. API compatibility vs ZMK v0.3

### 2.1 Table

All ZMK paths below are relative to `zmk-ws/app` and prefixed `ZMK/`; paths that
live in the ZMK repository root (docs, `modules/msgs`) are prefixed `ZMKREPO/`
(= `zmk-ws`). `ZMKREPO/app/...` and `ZMK/...` denote the same tree; both spellings
appear where the stock-ZMK path is quoted in full. All Zephyr paths are inside
`ZEPHYR/` (= `zmk-ws/zephyr`).

| # | API / integration point | Used by MOD | Present in ZMK v0.3 / Zephyr 3.5? |
|---|---|---|---|
| 1 | `zmk_hid_get_explicit_mods(void)` | `src/behavior_layout_shift_key_press.c:58`, `:211` | Yes — `ZMK/include/zmk/hid.h:344`; impl `ZMK/src/hid.c:39,51` |
| 2 | `zmk_hid_masked_modifiers_set/clear` | `src/behavior_layout_shift_key_press.c:157,159` | Yes — `ZMK/include/zmk/hid.h:353-354`; impl `ZMK/src/hid.c:280-292`; semantics `SET_MODIFIERS` masks explicit bits, `ZMK/src/hid.c:43-47` |
| 3 | `zmk_keycode_state_changed` struct / event encoding | not constructed directly; relies on `raise_*_from_encoded` | `ZMK/include/zmk/events/keycode_state_changed.h:13-20`; encoder `:24-47` (split explicit vs implicit mods via `is_mod`), raiser `:49-53` |
| 4 | `is_mod()`, keycode modifier range | indirectly via event encoder | `ZMK/include/zmk/keys.h:23-26`; `ZMK/src/hid.c:294-308` converts usage 0xE0–0xE7 to explicit mods |
| 5 | `struct zmk_behavior_binding_event` fields `.position`, `.timestamp` | `src/behavior_layout_shift_key_press.c:203,219,224`; `behavior_layout_shift_toggle.c:36` | `ZMK/include/zmk/behavior.h:25-32` |
| 6 | behavior driver API `.binding_pressed`, `.binding_released`, `.locality` | `behavior_layout_shift_key_press.c:271-278`; `behavior_layout_shift_toggle.c:56-63` | `ZMK/include/drivers/behavior.h:84-95` (fields at `:86-88`, locality enum `:79-82`; `BEHAVIOR_LOCALITY_CENTRAL` = 0) |
| 7 | `.parameter_metadata` (behavior metadata) | key-press metadata struct `behavior_layout_shift_key_press.c:250-269` | `ZMK/include/drivers/behavior.h:92-93`; read API `:270-290` |
| 8 | `.get_parameter_metadata = zmk_behavior_get_empty_param_metadata` (zero-arg) | `behavior_layout_shift_toggle.c:60-62` | `ZMK/include/drivers/behavior.h:198`, impl `ZMK/src/behavior.c:120-124` |
| 9 | `BEHAVIOR_DT_INST_DEFINE` | `behavior_layout_shift_key_press.c:283-286`; `behavior_layout_shift_toggle.c:82-85` | `ZMK/include/drivers/behavior.h:180-182` |
| 10 | `DEVICE_DT_INST_DEFINE`, `DEVICE_DT_GET`, `DEVICE_DT_NAME` | `src/layout_shift_map.c:208-210`; `layout_shift_map.h:9`; `behavior_layout_shift_toggle.c:70` | `ZEPHYR/include/zephyr/device.h:195`, `:229`, `:145-146` |
| 11 | `zmk_mod_flags_t`, `zmk_mod_t` | `src/layout_shift_map.h:14`; map C helpers | `ZMK/include/zmk/keys.h:13-14` (`uint8_t`) |
| 12 | `STRIP_MODS/SELECT_MODS/APPLY_MODS` | `layout_shift_map.h:61,78`; `behavior_layout_shift_key_press.c:62-121` | Macros live in `ZMK/include/dt-bindings/zmk/modifiers.h:17-19` (MOD includes that header directly) |
| 13 | `zmk_behavior_get_binding(name)` + `binding->behavior_dev` string lookup | `behavior_layout_shift_key_press.c:204,229`; `behavior_layout_shift_toggle.c:37` | `ZMK/include/zmk/behavior.h:46`; impl `ZMK/src/behavior.c:34-56` (by-name, `STRUCT_SECTION_FOREACH`); **v0.3 core behaviors still use this pattern** (`behavior_mod_morph.c:39`, `behavior_sticky_key.c:158`, `behavior_key_toggle.c:34`, `behavior_hold_tap.c:608`) |
| 14 | `raise_zmk_keycode_state_changed_from_encoded` | `behavior_layout_shift_key_press.c:224,247` | `ZMK/include/zmk/events/keycode_state_changed.h:49-53` |
| 15 | `DT_FOREACH_PROP_ELEM`, `DT_PROP_BY_IDX` | `src/layout_shift_map.c:192-197` | `ZEPHYR/include/zephyr/devicetree.h:2771`, `:760` |
| 16 | `DT_INST_FOREACH_PROP_ELEM`, `DT_INST_PROP_OR`, `DT_INST_PROP_LEN` | `behavior_layout_shift_toggle.c:74-80`; `layout_shift_map.c:206` | `ZEPHYR/include/zephyr/devicetree.h:4103`, `:3499` (`DT_INST_PROP_LEN` exists) |
| 17 | `DT_PHANDLE_BY_IDX`, `DT_HAS_COMPAT_STATUS_OKAY`, `DT_DRV_INST`, `DT_INST_FOREACH_STATUS_OKAY` | `behavior_layout_shift_toggle.c:70,72,87`; `layout_shift_map.c:45-49,212`; `behavior_layout_shift_key_press.c:280,286` | `ZEPHYR/include/zephyr/devicetree.h:1590`, `:3039`, `:3247`, `:4070` |
| 18 | Kconfig per-behavior instantiation / build gate `CONFIG_LAYOUT_SHIFT` | `MOD/CMakeLists.txt:8-15` (`target_sources_ifdef`) | `ZEPHYR/cmake/modules/extensions.cmake:1696` (`function(target_sources_ifdef)`); `CONFIG_ZMK_SPLIT`/`CONFIG_ZMK_SPLIT_ROLE_CENTRAL` exist in ZMK v0.3 |
| 19 | Module build integration: `zephyr/module.yml` with `build.cmake`, `kconfig`, `settings.dts_root` | `MOD/zephyr/module.yml:1-6` | Zephyr 3.5 supports `settings.dts_root` — `ZEPHYR/doc/develop/modules.rst:876-906`, schema `ZEPHYR/scripts/zephyr_module.py:79-89`; bindings under `<dts_root>/dts/bindings` — `ZEPHYR/doc/build/dts/bindings-intro.rst:112` |
| 20 | DT bindings for custom compatibles incl. `one_param.yaml`/`zero_param.yaml`/`behavior-metadata.yaml` | `MOD/dts/bindings/behaviors/zmk,behavior-layout-shift-key-press.yaml:6-8` (one_param); `zmk,behavior-layout-shift-toggle.yaml:6-27` (zero_param + `layout-maps`/`toggle-mode`); `zmk,layout-shift-map.yaml` | `ZMKREPO/app/dts/bindings/behaviors/one_param.yaml:1-17`, `zero_param.yaml:1-12`, `behavior-metadata.yaml:4-6` (all exist in v0.3) |
| 21 | settings (`SETTINGS_STATIC_HANDLER_DEFINE`, `settings_save_one`, `settings_name_steq`, `settings_read_cb`) | `layout_shift_map.c:95-99,131-171` | `ZEPHYR/include/zephyr/settings/settings.h:202-212` is the 6-argument form MOD uses (name, tree, get, set, commit, export); ZMK uses the same 6-arg form (`ZMK/src/keymap.c:894-895`); `settings_load()` called from `ZMK/src/main.c:25-27` |
| 22 | `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` | `layout_shift_map.c:97` | `ZMKREPO/app/Kconfig:627-630` (default 60000 ms), documented `ZMKREPO/docs/docs/config/system.md:20` |
| 23 | logging `LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL)` | all MOD C files | ZMK v0.3 uses the same (e.g. `ZMK/src/behaviors/behavior_key_press.c:17`); `CONFIG_ZMK_LOG_LEVEL` exists (`ZMK/src/main.c:13`) |
| 24 | `SYS_INIT`, `POST_KERNEL`, `CONFIG_KERNEL_INIT_PRIORITY_DEFAULT`, `k_work_delayable`/`k_work_reschedule` | `layout_shift_map.c:74-80,95-99,210,214` | Standard Zephyr 3.5 APIs (used identically by ZMK, e.g. `ZMK/src/rgb_underglow.c:285`) |

### 2.2 Would an unmodified build compile on ZMK v0.3?

**Yes — expected to compile.** Three independent reasons:

1. Every symbol in §2.1 exists at `edf5c081` with matching arity/types; a sample of
   the strongest matches are the `behavior_driver_api` field names
   (`binding_pressed`, `binding_released`, `locality`, `parameter_metadata`,
   `get_parameter_metadata`; `ZMK/include/drivers/behavior.h:84-95`) and the
   `zmk_hid_masked_modifiers_*` prototypes (`ZMK/include/zmk/hid.h:353-354`) — both
   are easy to get wrong across ZMK versions, and both are present in v0.3.
2. The API surface MOD uses is identical between the v0.3 tag and the exact commit
   MOD CI builds against (`abb64ba3`, §1.2 diff).
3. The Zephyr revision is identical (`v3.5.0+zmk-fixes`) for both.

Nothing in the analysis would fail to compile. Things that are noteworthy but not
fatal:

- MOD sets the deprecated `label` property on behavior nodes (`layout_shift.dtsi:18,27,35,43`;
  `layout_shift_kp_override.dtsi:12,19`). `label` is declared deprecated for behavior
  bindings (`ZMKREPO/app/dts/bindings/behaviors/one_param.yaml:7-10`,
  `zero_param.yaml:7-10`) but still accepted, and it is **semantically significant**
  in Zephyr 3.5: it overrides the device name (`ZEPHYR/include/zephyr/device.h:145-146`).
  This is the source of the Studio identity problem in §3.4.
- The module's CMakeLists uses `find_package(Zephyr)` + `project()`
  (`MOD/CMakeLists.txt:3-6`), which is unusual for a Zephyr module but is exactly
  what MOD CI exercises through `-DZMK_EXTRA_MODULES` (`test.yml:86-100`), so it is
  proven by CI, not by ZMK v0.3 itself.
- The `Kconfig` `default y` (`MOD/Kconfig:3-6`) enables the module on both halves of
  the split; only behavior-locality-`CENTRAL`/report code is compiled on the
  central side (`MOD/CMakeLists.txt:8-15`). See risk R8 for the peripheral image.

### 2.3 Anything that would behave differently?

- No API-level behavior difference was found between v0.3 and MODCI in the event,
  HID, behavior and metadata code; the only changed area (`v0.3..abb64ba3`) is the
  unrelated layer-lock feature.
- The module deliberately relies on v0.3's ordering: the mapping replaces keycode
  events before `hid_listener` registers modifiers, so `zmk_hid_get_explicit_mods()`
  returns the *mapped* explicit modifiers (see §4/§5). That is consistent at v0.3.
- **[UNVERIFIED]** Runtime behavior cannot be confirmed without building; all API
  compatibility evidence is static.

---

## 3. Studio / metadata analysis

### 3.1 Devicetree nodes and their properties

| Node (label: name) | file:line | `display-name` | `/omit-if-no-ref/` | `#binding-cells` | `label` property | Studio-visible when unused? |
|---|---|---|---|---|---|---|
| `kpls: layout_shift_key_press` | `MOD/dts/layout_shift.dtsi:15-20` | "Key Press with Layout Shift" `:19` | **No** | 1 `:17` | `"LAYOUT_SHIFT_KEY_PRESS"` `:18` | **Yes** in non-override mode (node not omit) |
| `tog_ls: toggle_layout_shift` | `MOD/dts/layout_shift.dtsi:23-29` | "Toggle Layout Shift" `:28` | **Yes** `:23` | 0 `:25` | `"LAYOUT_SHIFT_TOGGLE"` `:27` | No — removed unless phandle-referenced |
| `tog_ls_on: toggle_layout_shift_on` | `MOD/dts/layout_shift.dtsi:31-37` | "Toggle Layout Shift On" `:36` | **Yes** `:31` | 0 `:33` | `"LAYOUT_SHIFT_TOGGLE_ON"` `:35` | No — same |
| `tog_ls_off: toggle_layout_shift_off` | `MOD/dts/layout_shift.dtsi:39-45` | "Toggle Layout Shift Off" `:44` | **Yes** `:39` | 0 `:41` | `"LAYOUT_SHIFT_TOGGLE_OFF"` `:43` | No — same |
| `mtls: layout_shift_mod_tap` | `MOD/dts/layout_shift.dtsi:48-55` | "Mod-Tap with Layout Shift" `:54` | **No** | 2 `:50` | none | **Yes** in non-override mode (node not omit) |
| `original_key_press` | `MOD/dts/layout_shift_kp_override.dtsi:9-13` | none | No | 1 `:11` | `"KEY_PRESS"` `:12` | Yes, when override dtsi is included |
| `kp: key_press` (overridden) | `MOD/dts/layout_shift_kp_override.dtsi:16-20` (merges stock `ZMKREPO/app/dts/behaviors/key_press.dtsi:14-18`) | inherits stock `"Key Press"` (`key_press.dtsi:17`) | inherited from `ZMK_BEHAVIOR_OMIT(KP)` (`key_press.dtsi:11-13`); kept by `ZMK_BEHAVIORS_KEEP_ALL` or any keymap use | inherited `<1>` (`key_press.dtsi:16`) | **`"LAYOUT_SHIFT_KEY_PRESS"`** `:19` | Yes (kp always used) |
| map nodes (`layout_shift_map_*`) | `MOD/dts/layout_shift_maps.dtsi:5,44,70` | — (not behaviors) | **Yes** `:5,44,70` | — | none | Not applicable (not in behavior list) |

### 3.2 Studio behavior enumeration and the `/omit-if-no-ref/` interaction

Concrete mechanism:

1. ZMK Studio's `behaviors` RPC `list_all_behaviors` iterates **all registered
   behavior devices** (`ZMK/src/studio/behavior_subsystem.c:19-42`, iteration at
   `:21`; ids come from `zmk_behavior_local_id_map`). There is no "keymap usage"
   filter: if a behavior device exists, it is listed.
2. A behavior device only exists if its DT node survives preprocessing/editing.
   ZMK's own behaviors are conditionally `/omit-if-no-ref/` via
   `ZMK_BEHAVIOR_OMIT(name)` (`ZMKREPO/app/include/dt-bindings/zmk/behaviors.h:7-9`;
   e.g. `ZMKREPO/app/dts/behaviors/key_press.dtsi:11-13`), and the Studio build snippet
   defines `ZMK_BEHAVIORS_KEEP_ALL` (`ZMKREPO/app/snippets/studio-rpc-usb-uart/snippet.yml:4-8`,
   documented `ZMKREPO/docs/docs/features/studio.md:109`) so that **core** behaviors are
   all built and thus selectable.
3. MOD's nodes hard-code bare `/omit-if-no-ref/` instead of the
   `ZMK_BEHAVIOR_OMIT()` macro, so `ZMK_BEHAVIORS_KEEP_ALL` does **not** keep them.
   Zephyr's dtlib removes such nodes when they are never referenced **as a phandle
   in a property value** (`ZEPHYR/scripts/dts/python-devicetree/src/devicetree/dtlib.py:1880-1887`
   and `:1834-1835`; test demonstrating the exact rules
   `ZEPHYR/scripts/dts/python-devicetree/tests/test_dtlib.py:1108-1160`).
   A configuration-only `&tog_ls { layout-maps = …; };` overlay is a *label*
   reference, not a phandle reference, and does **not** keep the node. Empirically
   verified with the same source shape and `dtc -I dts -O dts`:

   ```
   /omit-if-no-ref/ tog_phandle: …;   bindings = <&tog_phandle>;  -> kept (phandle)
   /omit-if-no-ref/ tog_labelonly: …; &tog_labelonly { … };       -> REMOVED
   keep_always: … (no omit)                                        -> kept
   ```

   Consequence for Studio: the three module toggles are selectable **only after
   something phandle-references them** (normally a keymap binding, or e.g. a macro
   binding). If a user only writes the README's `&tog_ls { layout-maps = …; };`
   block and does not put `&tog_ls` into a keymap, the node (and its `layout-maps`
   property) silently disappears. In the non-override (`layout_shift.dtsi`-only)
   mode, `kpls` and `mtls` are not marked omit and therefore always add two entries
   to Studio's behavior picker.

### 3.3 Zero-argument metadata mechanics

- The toggle driver registers `get_parameter_metadata = zmk_behavior_get_empty_param_metadata`
  (`MOD/src/behavior_layout_shift_toggle.c:60-62`), which sets `sets_len = 0`
  (`ZMK/src/behavior.c:120-124`).
- ZMK Studio's `get_behavior_details` encodes `display_name` + the
  `repeated BehaviorBindingParametersSet metadata` (`ZMK/src/studio/behavior_subsystem.c:154-210`;
  protobuf: `ZMKREPO/modules/msgs/zmk-studio-messages/proto/zmk/behaviors.proto:27-36`).
  With `sets_len = 0` the metadata list is empty.
- A binding with zero parameters is valid only if `param1 == 0 && param2 == 0` when
  the metadata has no sets (`ZMK/src/behavior.c:212-230`); Studio validates every
  binding it writes through this function (`ZMK/src/studio/keymap_subsystem.c:131-145`
  → `ZMK/src/behavior.c:240-259`). This is exactly how ZMK's own zero-arg behaviors
  work (`&none` in `ZMK/src/behaviors/behavior_none.c:33`,
  `&key_repeat` in `behavior_key_repeat.c:70-72`).
- `#binding-cells = <0>` comes from the DT binding
  (`MOD/dts/bindings/behaviors/zmk,behavior-layout-shift-toggle.yaml:8` includes
  `zero_param.yaml`, which constrains `#binding-cells` to 0 — `ZMKREPO/app/dts/bindings/behaviors/zero_param.yaml:11-13`).
- Therefore a DT node with `compatible = "zmk,behavior-layout-shift-toggle"`,
  `#binding-cells = <0>`, `display-name = "Toggle Ctrl GUI"` and `layout-maps = …`
  is a **zero-argument Studio behavior named "Toggle Ctrl GUI"**, with no C changes.

### 3.4 Is the `&kp` override dtsi safe for Studio-stored keymaps?

**No, not as shipped.** The mechanism, step by step (all ZMK v0.3):

1. Keymap bindings are compiled to a behavior **device name**:
   `ZMK_KEYMAP_EXTRACT_BINDING` → `.behavior_dev = DEVICE_DT_NAME(DT_PHANDLE_BY_IDX(...))`
   (`ZMK/include/zmk/keymap.h:79-85`; used by keymap, combos, macros, tap-dance,
   input-processor behaviors, hold-tap config, etc.).
2. `DEVICE_DT_NAME(node)` is `DT_PROP_OR(node, label, DT_NODE_FULL_NAME(node))`
   (`ZEPHYR/include/zephyr/device.h:145-146`, documented in `:123-132`). In ZMK v0.3
   the stock `kp` node has **no** `label` property (`ZMKREPO/app/dts/behaviors/key_press.dtsi:14-18`),
   so the stock `&kp` device is named `key_press`.
3. MOD's `layout_shift_kp_override.dtsi:16-20` merges into the same node and sets
   `label = "LAYOUT_SHIFT_KEY_PRESS"` → the device is now named
   `LAYOUT_SHIFT_KEY_PRESS` (also confirmed by processing the real dtsi with
   `clang -E` + `dtc`; §7.3 output shows `label = "LAYOUT_SHIFT_KEY_PRESS"` on the
   merged `key_press` node).
4. Studio identifies behaviors by **local ID**, not by name:
   - keymap RPC `get_keymap` maps each binding name to a local ID
     (`ZMK/src/studio/keymap_subsystem.c:34-38` → `zmk_behavior_get_local_id`);
   - **saving** a Studio keymap stores that local ID (`ZMK/src/keymap.c:456-515`,
     `LAYER_BINDING_SETTINGS_KEY` at `:482`, save at `:486-515`);
   - **loading** resolves `local ID → device name` (`ZMK/src/keymap.c:880-910`, name
     lookup `:895-906`).
   - Local IDs are keyed by **device name** in both selectable implementations:
     CRC16 of the name (`ZMK/src/behavior.c:290-298`) or the settings table that
     persists `local_id → device name` (`ZMK/src/behavior.c:304-369`; Studio selects
     `ZMK_BEHAVIOR_LOCAL_IDS` and `SETTINGS` in `ZMK/src/studio/Kconfig:41-46`; the
     choice has no explicit `default`, and Kconfig picks the first visible symbol
     (`ZEPHYR/scripts/kconfig/kconfiglib.py:5439-5452`), which is
     `ZMK_BEHAVIOR_LOCAL_ID_TYPE_SETTINGS_TABLE` (`ZMKREPO/app/Kconfig.behaviors:18-42`)).
5. Renaming the device therefore changes the `&kp` local ID. On the first boot after
   flashing a firmware built with MOD's override dtsi:
   - the stored `local_id → name` entry for `key_press` no longer matches any device
     (settings-table case: `ZMK/src/behavior.c:331-338` returns `-EINVAL`; the
     device gets a **new** ID in `behavior_handle_commit`, `:344-369`);
   - every previously saved Studio keymap binding that pointed at `&kp` resolves to
     `NULL` (`ZMK/src/keymap.c:895-906` logs "no device found by that local ID"), and
     the runtime invocation then logs "No behavior assigned" and returns transparent
     (`ZMK/src/behavior.c:73-78`) — those keys stop working;
   - Studio's `get_keymap` reports such bindings with
     `zmk_behavior_get_local_id(NULL) = UINT16_MAX` (`ZMK/src/behavior.c:264-271`),
     i.e. unassigned.
6. **Parameter compatibility is fine**, only identity breaks: the merged `kp` node
   keeps `#binding-cells = <1>` and the module's parameter metadata is an exact copy
   of the core one ("Key", `BEHAVIOR_PARAMETER_VALUE_TYPE_HID_USAGE`,
   `MOD/src/behavior_layout_shift_key_press.c:250-268` vs
   `ZMK/src/behaviors/behavior_key_press.c:19-38`). So the *only* fatal issue is the
   `label`-induced device rename — which is precisely "behavior identity".
7. Additional fragility in the same file: after the override, **two** nodes have
   compatible `zmk,behavior-layout-shift-key-press` (`kpls` in
   `layout_shift.dtsi:15-20` and the overridden `kp` in
   `layout_shift_kp_override.dtsi:16-20`), while the driver defines **only
   instance 0** (`MOD/src/behavior_layout_shift_key_press.c:280-286`
   `BEHAVIOR_DT_INST_DEFINE(0, …)`). Zephyr explicitly does not guarantee which node
   gets instance 0 (`ZEPHYR/include/zephyr/devicetree.h:248-265`). It happens to
   work because both nodes carry the same `label` value (so the device name is the
   same either way), but the Studio `display-name` shown for that device then
   depends on which node won (`"Key Press"` vs `"Key Press with Layout Shift"`).
   Verified by parsing the real include chain: both nodes with the same compatible
   are present, plus `original_key_press` with `label = "KEY_PRESS"` (§7.3).

**Safe variant that keeps Studio compatibility** (verified by DTS parse, no module C
changes; see §3.5): re-open `&kp` with only the compatible changed in our own
`.dtsi`:

```dts
#include <behaviors.dtsi>

&kp {
    compatible = "zmk,behavior-layout-shift-key-press";
};
```

The merged node then has `compatible = "zmk,behavior-layout-shift-key-press"`,
`#binding-cells = <1>`, `display-name = "Key Press"` and **no** `label`, so
`DEVICE_DT_NAME` remains `key_press`; with `layout_shift.dtsi` **not** included,
`kp` is the only node with that compatible, so `BEHAVIOR_DT_INST_DEFINE(0, …)` is
deterministic (single instance). All existing bindings (`mt`/`lt`/`gresc`/`sk`
reference `&kp` by phandle — `ZMKREPO/app/dts/behaviors/mod_tap.dtsi:19`,
`layer_tap.dtsi:19`, `gresc.dtsi:19`, `sticky_key.dtsi:18`) then resolve to the
layout-shift implementation under the unchanged name `key_press`.

Risks that remain with that variant: it depends on the documented single-instance
contract of the module and on `label`-less node naming; both are covered by pinning
the module SHA and by a build-time assertion/test (see R1).

### 3.5 Can MOD provide "Toggle Ctrl GUI" without C changes?

**Yes.** A config-defined node is sufficient:

```dts
/* config/toucan_cg_toggle.dtsi — include after <behaviors.dtsi> */
#include <layout_shift_maps.dtsi>   /* module dts_root include; provides the swap map */

/ {
    behaviors {
        toggle_ctrl_gui: toggle_ctrl_gui {
            compatible = "zmk,behavior-layout-shift-toggle";
            #binding-cells = <0>;
            display-name = "Toggle Ctrl GUI";
            toggle-mode = "flip";
            layout-maps = <&layout_shift_map_swap_ctrl_cmd>;
        };
    };
};
```

- Required properties are satisfied: `layout-maps` is required by the binding
  (`MOD/dts/bindings/behaviors/zmk,behavior-layout-shift-toggle.yaml:11-15`); the
  module's swap map maps `LEFT_CONTROL ↔ LEFT_COMMAND` / `RIGHT_CONTROL ↔
  RIGHT_COMMAND` (`MOD/dts/layout_shift_maps.dtsi:70-78`, where
  `LEFT_COMMAND` = `LEFT_GUI`, `ZMK/include/dt-bindings/zmk/keys.h:785-814`), which
  is exactly LCTRL↔LGUI / RCTRL↔RGUI.
- No `/omit-if-no-ref/` (so Studio lists it even when unused), no `label` (so the
  device name — and therefore the persisted Studio local ID — is the stable node
  name `toggle_ctrl_gui`; renaming the node later would change the ID).
- Verified end-to-end at the DTS level: preprocessing
  `#include <behaviors.dtsi>` + `#include <layout_shift_maps.dtsi>` + the overlay
  above and parsing with `dtc` yields exactly one `key_press` node with the new
  compatible, `#binding-cells = <1>`, `display-name = "Key Press"`, no `label`; the
  custom toggle node with `display-name = "Toggle Ctrl GUI"` and
  `layout-maps = <&layout_shift_map_swap_ctrl_cmd>`; and only the referenced swap
  map survives while the unused JIS/Dvorak maps are dropped by `/omit-if-no-ref/`
  (§7.3).
- The README example for custom toggle nodes omits `display-name`
  (`MOD/README.md:176-211`), so copying it verbatim would give a Studio entry named
  after the DT node (`DEVICE_DT_NAME` fallback,
  `ZMK/include/drivers/behavior.h:45-48`). Adding `display-name` is required for the
  exact requirement wording.

---

## 4. Coverage matrix

Transformation means "the module rewrites the keycode before ZMK's HID listener sees
it", which only happens for keycodes passing through `&kpls` or an overridden `&kp`.
Two modes are distinguished:

- **kpls-only** (module included as `layout_shift.dtsi`, user writes `&kpls`): only
  keycodes literally written as `&kpls` are transformed.
- **kp-override** (the integration MOD advertises for unmodified keymaps): every
  keycode routed through a `&kp` device is transformed. This is the mode a
  transparent `CG_TOGG` requires.

| # | Input path | ZMK v0.3 evidence (file:line) | kpls-only | kp-override | Notes |
|---|---|---|---|---|---|
| 1 | Plain `&kp` | node `ZMKREPO/app/dts/behaviors/key_press.dtsi:14-18`; raises encoded param `ZMK/src/behaviors/behavior_key_press.c:40-50` | No (unless rewritten to `&kpls`) | **Yes** | The primary path. |
| 2 | Hold-tap / mod-tap **hold** modifier (e.g. `&mt LCTRL A`) | stock `mt` uses `bindings = <&kp>, <&kp>` `ZMKREPO/app/dts/behaviors/mod_tap.dtsi:19`; hold invocation `ZMK/src/behaviors/behavior_hold_tap.c:405-431`; config names `:862-864` | No | **Yes** | Hold param (e.g. `LCTRL`) reaches `&kp` as param1, so it is swapped. Custom hold-tap nodes whose `bindings` contain `&mo`, etc. are only covered for their `&kp` slots. |
| 3 | Hold-tap **tap** | `mod_tap.dtsi:19`; `layer_tap.dtsi:19` (`<&mo>, <&kp>`); tap invocation `behavior_hold_tap.c:435-459` | No | **Yes** | Tap keycode goes through `&kp`. |
| 4 | Sticky key `&sk` | `bindings = <&kp>` `ZMKREPO/app/dts/behaviors/sticky_key.dtsi:14-20`; press/release invoke the binding `ZMK/src/behaviors/behavior_sticky_key.c:104-137` | No | **Yes** | Press/release both use the same stored binding param (`:106-109`, `:122-126`); pairing inside the module works via its position/keycode table. |
| 5 | Sticky layer `&sl` | same file `:25-32`, binding is `&mo` | No | n/a | Layer index only, no keycode. |
| 6 | Key toggle `&kt` | `ZMK/src/behaviors/behavior_key_toggle.c:30-48` raises `binding->param1` **directly** | **No** | **No** | Uncovered: `&kt LCTRL` would not be swapped (it is a rare behavior, but it is a real gap if used on the Ctrl/GUI key). |
| 7 | Key repeat `&key_repeat` | listener stores the already-emitted `zmk_keycode_state_changed` (`ZMK/src/behaviors/behavior_key_repeat.c:83-105`, explicit mods folded into implicit at `:98`), then replays it (`:33-65`) | **No** | **No re-transform** | It replays the *mapped* event, so repeating a swapped key repeats the swapped key (usually what you want); it does not re-consult the current toggle state, and it bypasses `&kp`. |
| 8 | Macro `bindings = <&kp …>` | macro config entries extracted with `ZMK_KEYMAP_EXTRACT_BINDING` (`ZMK/src/behaviors/behavior_macro.c:315-316`; config `:44-49`), invoked via `zmk_behavior_invoke_binding` (`ZMK/src/behavior_queue.c:40-50`, `behavior_macro.c:186-237`) | No | **Yes** (if macro entries are `&kp`) | Macro entries hold behavior names at compile time; with the override the name is still `key_press` (safe variant) or `LAYOUT_SHIFT_KEY_PRESS` (shipped override, works internally but breaks Studio identity). |
| 9 | Combo `bindings = <&kp …>` | `struct combo_cfg.behavior` built by `ZMK_KEYMAP_EXTRACT_BINDING(0, n)` (`ZMK/src/combo.c:77-101`, line 85); invoked `ZMK/src/combo.c:281-306` | No | **Yes** (if combo binding is `&kp`) | |
| 10 | Embedded modifiers `LC(x)` / `LG(x)` / `LS(x)` | encoded in the high byte; split into explicit/implicit in `ZMK/include/zmk/events/keycode_state_changed.h:24-47`; encoded keycodes defined in `ZMK/include/dt-bindings/zmk/modifiers.h:17-19` | No (unless `&kpls LC(x)`) | **Yes** | MOD translates embedded mods via `modifier_map` even when the base keycode has no map entry (`MOD/src/behavior_layout_shift_key_press.c:110-121`; map init `MOD/src/layout_shift_map.c:175-190`). Module test evidence: `LC(A)` → implicit mods `0x08` (LGUI) and `LG(A)` → implicit `0x01` (LCTL) in `MOD/tests/layout-shift/swap-ctrl-cmd-embedded/keycode_events.snapshot:1-4`. |
| 11 | Caps word | zero-arg behavior `ZMKREPO/app/dts/behaviors/caps_word.dtsi:15-20`; listener mutates implicit mods of already-raised events `ZMK/src/behaviors/behavior_caps_word.c:120-158` | n/a | n/a | It is not a keycode producer; its event mutation happens after the behavior raised the event, so there is nothing for `&kp` wrapping to cover. It only adds Shift-like implicit mods (config `mods`, default `MOD_LSFT`, `:170`), not Ctrl/GUI, so `CG_TOGG` semantics are unaffected. |
| 12 | Mod-morph | `ZMK/src/behaviors/behavior_mod_morph.c:37-73`; morph chosen by `zmk_hid_get_explicit_mods() & cfg->mods` (`:48`) and invokes its binding (`:54`, `:70`); e.g. `&gresc` `ZMKREPO/app/dts/behaviors/gresc.dtsi:16-22` | No | **Yes** for the invoked `&kp` | Two notes: (a) `gresc`'s built-in bindings are `&kp ESC`, `&kp GRAVE` (`gresc.dtsi:19`) so they are swapped too; (b) the morph decision sees the **mapped** explicit mods (because mapping happens before `hid_listener` registers them) — physical Ctrl now matches `MOD_LGUI` masks and vice versa. That is "logical mod" semantics, but it is a behavior change to be aware of. |
| 13 | Tap-dance | bindings extracted `ZMK/src/behaviors/behavior_tap_dance.c:255-272`; invoked `:110-140` | No | **Yes** (if dance entries are `&kp`) | Custom entries using `&mo` etc. are not keycodes. |
| 14 | Layer behaviors `&mo`, `&tog`, `&to`, `&lt` hold | layer ids only, e.g. `ZMK/src/behaviors/behavior_momentary_layer.c`, `behavior_toggle_layer.c`, `behavior_to_layer.c` | n/a | n/a | No keycode. |
| 15 | Trackpad input-processor `&kp` bindings (core `zmk,input-processor-behaviors`) | TOUCAN `boards/shields/toucan/toucan.dtsi:121-130` (swipe mapper: `<&kp LG(TAB)>, <&kp LG(RIGHT)>, <&kp LG(D)>, <&kp LG(LEFT)>`); driver `ZMK/src/pointing/input_processor_behaviors.c:32-65` uses `ZMK_KEYMAP_EXTRACT_BINDING` (`:73-78`) then `zmk_behavior_invoke_binding` (`:55`) | No | **Yes** (including embedded mods) | Runs on the central image in practice: `trackpad_listener`/processors are enabled in `TOUCAN/boards/shields/toucan/toucan_left.overlay:46-52`, and the right side only forwards split input (`TOUCAN/boards/shields/toucan/toucan_right.overlay:83-85`, `toucan.dtsi:134-157`). `&mo 4` in `is_touching_processor` is not a keycode. |
| 16 | Trackpad `zmk,input-processor-zoom` bindings | TOUCAN `toucan.dtsi:100-111` (`<&kp LG(MINUS)>, <&kp LG(EQUAL)>`); driver is the external `beekeeb/zmk-input-zoom` (`TOUCAN/config/west.yml:16-17`, revision `main`) — **not present in the local read-only sources** | No | **Assumed yes, [UNVERIFIED]** | The bindings are `&kp` phandles, and the processor is modelled on the ZMK input-processor behavior API, but its invocation code could not be read offline. This is the one explicitly unresolved coverage item; it should be checked in the build environment or by reading `zmk-input-zoom` once available. |
| 17 | Mouse buttons `&mkp` | `ZMK/src/behaviors/behavior_mouse_key_press.c:43-68` uses `input_report_key`, never a keycode event | **No** | **No** | Uncovered by design; irrelevant for Ctrl/GUI swap (mouse buttons are not modifiers). |
| 18 | Sensor rotate key press | `ZMKREPO/app/dts/behaviors/sensor_rotate_key_press.dtsi:11-15` (`<&kp>, <&kp>`), invocation via binding `ZMK/src/behaviors/behavior_sensor_rotate_common.c:19,62` | No | **Yes** (if present) | Toucan2 has no encoders, so n/a on this board. |
| 19 | Studio-assigned bindings | set path `ZMK/src/studio/keymap_subsystem.c:131-145` → `ZMK/src/keymap.c:266-306`; runtime path is the same static-binding invoke `ZMK/src/keymap.c:690-705` | n/a | **Yes** | Assigning `&kp` from Studio produces the same device-name binding, so the override applies (and the safe variant keeps the ID). Studio can also assign the new `toggle_ctrl_gui` behavior. |
| 20 | Keycodes produced directly by a behavior (not through a binding) | only `behavior_key_press.c:43,49`, `behavior_key_toggle.c:37-44`, `behavior_key_repeat.c:46,63` call `raise_zmk_keycode_state_changed*` (`grep` in §7.2) | — | — | This is the complete list of bypassing producers: key press (covered via override), key toggle (not covered), key repeat (replay of mapped events). |

**Explicitly uncovered / partially covered paths:** `&kt` (key toggle), `&key_repeat`
(no fresh transformation), `&mkp` (no keycode path), any custom behavior that raises
keycode events itself instead of invoking a DT binding, and
`zmk,input-processor-zoom` (unverified). For the specific requirement ("swap
LCTRL↔LGUI, RCTRL↔RGUI"), the only practically relevant gap is `&kt` used on a
Ctrl/GUI key; `&key_repeat` replays the already-swapped event, which is usually
desirable.

All explicit-modifier HID state originates from keycode events
(`ZMK/src/hid_listener.c:44`, `ZMK/src/hid.c:294-308`); no behavior calls
`zmk_hid_register_mod(s)` directly (§7.2), so there is no other modifier path to
intercept.

---

## 5. Toggle-mid-press semantics and persistence mechanics

### 5.1 Press/release pairing (mid-press correctness)

MOD's key-press behavior keeps a per-device table of up to
`CONFIG_LAYOUT_SHIFT_MAX_PRESSED_KEYS` presses (default 16, `MOD/Kconfig:11-17`):
`{position, original_keycode, mapped_keycode}` plus a masked-mods value
(`MOD/src/behavior_layout_shift_key_press.c:127-138`).

- On **press** it computes the mapped keycode from the current map state, stores the
  triple keyed by `(event.position, binding->param1)` and raises the *mapped* press
  (`:202-225`).
- On **release** it looks up the stored triple by `(position, original_keycode)` and
  raises the *stored mapped* keycode (`:184-200`, `:227-248`). It does **not**
  re-evaluate the maps, so a toggle between press and release cannot desynchronise
  the pair. If no stored mapping exists (overflow, or a release without a recorded
  press) it falls back to a fresh lookup with the *current* state (`:238-243`) —
  this is the only way a release could disagree with its press.
- Toggling the map state does not touch HID state at all; the toggle behavior only
  flips the map flag and schedules a save (`MOD/src/behavior_layout_shift_toggle.c:35-49`,
  released returns opaque `:51-54`). Consequently held keys keep their old mapping
  until released, and keys pressed after the toggle use the new mapping.
- Module test evidence for mid-press toggling:
  `MOD/tests/layout-shift/toggle-mid-press/native_posix_64.keymap:8-17` presses
  `&kpls EQUAL`, toggles the map off, then releases; the snapshot
  (`…/keycode_events.snapshot:1-2`) shows the release still uses the mapped
  `0x2D` + implicit Shift, i.e. the press/release pair stays matched.
- Forcing cases where pairing can fail: (a) >16 simultaneous translated presses →
  `store_key_mapping` returns `-ENOMEM` (`:165-171`) while the press is still emitted,
  so the release re-looks-up with possibly changed state; (b) a release that arrives
  with a different `original_keycode` than the press (e.g. active layer changed
  between press/release — ZMK invokes the release on the layer captured at press
  time, `ZMK/src/keymap.c:707-724`, so this is unlikely but not impossible).
- Modifier masking: the behavior computes "unwanted" held modifiers and applies
  `zmk_hid_masked_modifiers_set/clear` unioned across held presses
  (`behavior_layout_shift_key_press.c:140-163`; HID masking `ZMK/src/hid.c:43-47,280-292`).
  For the Ctrl/GUI swap map `optional_mods = 0xFF` (`LAYOUT_SHIFT_OPTIONAL_ALL`,
  `MOD/dts/dt-bindings/zmk/layout_shift.h:10`; map `layout_shift_maps.dtsi:70-78`),
  so `unwanted_modifiers()` (`:140-145`) always returns 0 and masking is a no-op.
  Consequence: with `CG_TOGG` active, other held modifiers are preserved in the
  mapped event. **[UNVERIFIED but source-level clear]** Because the mapped event for
  a modifier target (`LEFT_COMMAND`) carries those held modifiers as
  `explicit_modifiers` (`ZMK/include/zmk/events/keycode_state_changed.h:35-39` treats
  usage 0xE0–0xE7 as explicit), ZMK's ref-counted explicit-modifier registration
  (`ZMK/src/hid.c:36-76`) will count e.g. Shift twice if Shift is held while the
  swapped Ctrl key is pressed: the mapped press re-registers Shift, and releasing
  the physical Shift decrements once, leaving Shift asserted until the swapped key
  is released. This needs a `native_posix_64` test (Shift held + Ctrl press + release
  order) before shipping an `&kp`-override integration.

### 5.2 Persistence

- State is per layout-map device: `bool active; bool dirty;`
  (`MOD/src/layout_shift_map.h:24-30`). Default state is **off** (data is
  zero-initialised; there is no `default-active`-style DT property).
- On toggle: `layout_shift_map_update()` sets `active`/`dirty` and returns whether
  anything changed; the toggle behavior then calls `layout_shift_map_schedule_save()`
  (`MOD/src/behavior_layout_shift_toggle.c:39-46`, `MOD/src/layout_shift_map.c:82-93,95-99`).
- Save is a delayable work item re-armed on every change:
  `k_work_reschedule(&layout_shift_save_work, K_MSEC(CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE))`
  (`layout_shift_map.c:95-99`) — i.e. **the module's debounce is ZMK's global
  settings debounce**, whose default is **60000 ms** (`ZMKREPO/app/Kconfig:627-630`;
  `ZMKREPO/docs/docs/config/system.md:20`).
- The handler writes `layout_shift/m/<map-device-name>` holding the `bool` state
  (`layout_shift_map.c:129-148`). For the swap map the settings key is therefore
  `layout_shift/m/layout_shift_map_swap_ctrl_cmd` (device name = node name, no
  `label` on map nodes — `layout_shift_maps.dtsi:70`).
- Load is a static settings handler registered with `SETTINGS_STATIC_HANDLER_DEFINE`
  (`layout_shift_map.c:150-171`); ZMK calls `settings_load()` in `main()`
  (`ZMK/src/main.c:25-27`), after driver `POST_KERNEL` init and after the module's
  `APPLICATION` `SYS_INIT` that sorts map devices (`layout_shift_map.c:74-80,214`),
  so the mapping from settings key to device is ready.
- Persistence is gated by `CONFIG_LAYOUT_SHIFT_PERSISTENT_STATE` (default `y`,
  `MOD/Kconfig:25-31`), which `select SETTINGS`.
- **Debounce consequence for `CG_TOGG`:** the toggle is not durable until the
  60-second (default) debounce expires. Power-off / battery pull / deep sleep inside
  that window loses the toggle. QMK's `CG_TOGG` (`QK_MAGIC_TOGGLE_CTL_GUI`) writes
  `eeconfig_update_keymap()` immediately on press and also calls
  `clear_keyboard()` before returning
  ([QMK magic keycodes](https://docs.qmk.fm/keycodes_magic),
  [process_magic.c](https://github.com/qmk/qmk_firmware/blob/master/quantum/process_keycode/process_magic.c)),
  so if immediate durability is required, either set
  `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` much lower (it affects *all* ZMK settings
  writes, e.g. BLE/RGB, increasing flash write frequency) or patch/adopt an
  immediate save path. Note also that QMK clears the keyboard state when toggling
  (held keys are dropped), whereas MOD keeps held keys under the old mapping until
  their release; MOD's pairing is closer to the "toggling mid-press" requirement,
  but it is not identical to QMK.
- Studio keymap saving is independent: Studio saves bindings through
  `zmk_keymap_save_changes()`; the swap *state* is not part of the keymap and is
  stored in its own settings subtree, so re-flashing the keymap does not disturb it
  and vice versa.

---

## 6. Verdict and residual risks

### 6.1 Options

| Option | Effort | Meets "existing Studio keymap" requirement? | Meets zero-arg Studio behavior requirement? | Verdict |
|---|---|---|---|---|
| Adopt MOD as shipped (`layout_shift.dtsi` + `layout_shift_kp_override.dtsi`) | tiny | **No** — `&kp` device renamed via `label`, saved Studio bindings break (§3.4) | Yes (custom node, `display-name`) | **Reject** |
| Adopt MOD + project-local overlay (`layout_shift_maps.dtsi` + `&kp { compatible=… }` + own toggle node) | very small (DTS only, no C) | **Yes**, if the overlay is written as in §3.4/§3.5 (no `label`, single compatible instance) | Yes | **Acceptable fallback** |
| Minimal patch of MOD (fork/pin) | ~1 dtsi line + ~8–15 lines C + 1 test | Yes, if patched as described below | Yes | Acceptable, but creates a maintained fork |
| Own module | larger (~250–400 LOC C + tests) | Yes by construction (own behavior identity; no `&kp` rename) | Yes | **Recommended for the long term**; no external fork, and it can be given the exact mid-press/persistence semantics required |

Patch sketch for "minimal patch" (if MOD is to be kept):

1. `MOD/dts/layout_shift_kp_override.dtsi:19` — delete
   `label = "LAYOUT_SHIFT_KEY_PRESS";` (and `:12` on `original_key_press`, or keep
   that unused node out entirely), so the `kp` device keeps the name `key_press`
   and Studio local IDs survive. Also change the re-declaration to a plain
   `&kp { compatible = …; };` overlay, or stop including `layout_shift.dtsi` from
   this file, so that only one node has the driver compatible.
2. `MOD/src/behavior_layout_shift_key_press.c:280-287` — replace the hard-coded
   single data + `BEHAVIOR_DT_INST_DEFINE(0, …)` with
   `DT_INST_FOREACH_STATUS_OKAY(...)` and per-instance data (≈8 lines), because in
   override mode both `kpls` and `kp` have the compatible and instance 0 is not
   guaranteed (`ZEPHYR/include/zephyr/devicetree.h:248-265`).
3. Add a test that includes `layout_shift_kp_override.dtsi` and checks the emitted
   events plus the device name (`DEVICE_DT_NAME`) — MOD's suite currently has no
   override coverage (§1.3).
4. Optional: an upstream PR for (1)+(2)+(3); otherwise vendor the module at the
   patched SHA and document the divergence.

### 6.2 Recommendation

- **Do not adopt the module unmodified.** The `label` in the kp override alone
  violates the explicit "no `&kp` replacement that risks behavior identity/param
  compatibility" requirement, and the override path is untested upstream.
- If `zmk-layout-shift` is used at all, use the **project-local overlay** variant
  (Zero C changes; §3.4/§3.5). Pin the module by SHA `c242c13…`, do not float
  `v2`, and add a build-time/CI assertion that `DEVICE_DT_NAME(kp)== "key_press"`
  and that `kp` has `#binding-cells = <1>`.
- Otherwise, the **own module** route is the lower-risk long-term option: it avoids
  the external fork, can use a report-level or single-behavior implementation with
  exactly the required semantics, and can be unit tested on the host (the
  deliverable repo already contains an own-module scaffold under `src/` at the time
  of writing; this analysis does not evaluate that implementation).

### 6.3 Residual risks (with evidence)

| ID | Risk | Severity | Evidence | Mitigation |
|---|---|---|---|---|
| R1 | Shipped kp override renames `&kp` device → Studio local IDs change → saved Studio keymaps lose their `&kp` bindings after firmware update | **High (requirement violation)** | `MOD/dts/layout_shift_kp_override.dtsi:19`; `ZEPHYR/include/zephyr/device.h:145-146`; `ZMK/include/zmk/keymap.h:79-85`; `ZMK/src/behavior.c:264-372`; `ZMK/src/keymap.c:880-910` | Do not use the shipped override; use the safe overlay (no `label`), or own module |
| R2 | Override mode has two nodes with the driver compatible while the C defines only instance 0; Zephyr does not guarantee instance assignment | Medium | `MOD/src/behavior_layout_shift_key_press.c:280-286`; `MOD/dts/layout_shift.dtsi:15-20` + `layout_shift_kp_override.dtsi:16-20`; `ZEPHYR/include/zephyr/devicetree.h:248-265` | Safe overlay (single compatible node) or patch with per-instance define |
| R3 | Persistence is delayed by `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` (default 60 s): toggle then power-off within 60 s loses state; QMK CG_TOGG persists immediately | Medium | `MOD/src/layout_shift_map.c:95-99`; `ZMKREPO/app/Kconfig:627-630`; `ZMKREPO/docs/docs/config/system.md:20` | Lower the debounce (affects all settings) or save immediately in the chosen implementation |
| R4 | Mid-press toggling while another modifier is held: the mapped modifier event carries the held modifier as explicit mods, double-registering it; predicted stale modifier until the swapped key is released | Medium **[UNVERIFIED: needs native_posix test]** | `MOD/src/behavior_layout_shift_key_press.c:85-99`; `ZMK/include/zmk/events/keycode_state_changed.h:35-39`; `ZMK/src/hid.c:36-76` | Add tests; if real, patch map/behavior to not copy held mods onto modifier-key targets (or use an own/report-level implementation) |
| R5 | Uncovered paths: `&kt` not swapped, `&key_repeat` replays old mapping, `&mkp` untouched, custom behaviors raising keycodes directly bypass the wrapper | Low–Medium (behavioral inconsistency only if used) | `ZMK/src/behaviors/behavior_key_toggle.c:30-48`; `behavior_key_repeat.c:33-65,83-105`; `behavior_mouse_key_press.c:43-68`; direct-producer grep §7.2 | Document; avoid `&kt` on Ctrl/GUI; a report-level own module would cover all of these uniformly |
| R6 | External dependency: no tags/releases, targets ZMK `main` (README), CI pinned to a post-v0.3 commit, kp-override mode untested; no assurance future `v2` stays v0.3-compatible | Medium | `MOD/README.md:60-67`; `MOD/.github/workflows/test.yml:23-24,46-47`; no test with `kp_override` (§1.3) | Pin SHA; vendor/fork if patched; periodic re-check |
| R7 | Multiple maps active at once change semantics (maps chain in `priority` order; masked-modifiers state is a single global in HID, shared with mod-morph `keep-mods`); only relevant if JIS/Dvorak maps are enabled together with the Ctrl/GUI map | Low for CG-only | `MOD/src/layout_shift_map.c:52-67,82-127`; `MOD/src/behavior_layout_shift_key_press.c:140-163`; `ZMK/src/behaviors/behavior_mod_morph.c:48-49,71` | Use only the `swap_ctrl_cmd` map for this feature (the overlay does) |
| R8 | Split/peripheral image: module C sources are only built when `!CONFIG_ZMK_SPLIT || CONFIG_ZMK_SPLIT_ROLE_CENTRAL`; on the peripheral the re-pointed `&kp` node has no device. Safe today because `key_press` is `CENTRAL` and no `EVENT_SOURCE` behavior uses `&kp` (`&reset` is the only event-source behavior; backlight/ext_power/rgb/soft_off are `GLOBAL`), but a future event-source composite using `&kp` would break | Low today | `MOD/CMakeLists.txt:8-15`; default locality 0 = CENTRAL (`ZMK/include/drivers/behavior.h:79-95`); locality grep §7.2; `TOUCAN/boards/shields/toucan/toucan_left.overlay:46-52` (trackpad processors enabled on central only) | Keep central-only integration; re-check if new event-source behaviors use `&kp` |
| R9 | Module toggles are hidden from Studio unless phandle-referenced (`/omit-if-no-ref/` is unconditional, unlike ZMK core's `ZMK_BEHAVIOR_OMIT()` + `ZMK_BEHAVIORS_KEEP_ALL`) | Low for our custom node (not omit), but surprising for README users | `MOD/dts/layout_shift.dtsi:23,31,39`; `ZMKREPO/app/include/dt-bindings/zmk/behaviors.h:7-9`; `ZEPHYR/scripts/dts/python-devicetree/src/devicetree/dtlib.py:1880-1887`; `ZMKREPO/app/snippets/studio-rpc-usb-uart/snippet.yml:4-8` | Our own toggle node must not be `/omit-if-no-ref/` (§3.5) |
| R10 | `label` properties are deprecated and change device naming; `original_key_press`/`mtls`/`kpls` add extra behavior-device entries and Studio picker clutter | Low | `MOD/dts/layout_shift.dtsi:18,27,35,43`; `MOD/dts/layout_shift_kp_override.dtsi:12,19`; `ZMKREPO/app/dts/bindings/behaviors/zero_param.yaml:7-10` | Project overlay avoids all of this |

### 6.4 Requirement check for the module (without patches)

| Requirement | Status |
|---|---|
| Swap LCTRL↔LGUI, RCTRL↔RGUI | Yes — map `swap_ctrl_cmd` (`MOD/dts/layout_shift_maps.dtsi:70-78`), verified by MOD tests `swap-ctrl-cmd-standalone`/`-embedded` snapshots |
| Persistent | Yes, after the debounce (§5.2); default off; risk R3 |
| Selectable in ZMK Studio as zero-argument behavior named "Toggle Ctrl GUI" | Yes via a config-defined DT node with `compatible = "zmk,behavior-layout-shift-toggle"`, `#binding-cells = <0>`, `display-name`, `layout-maps` — **no C changes** (§3.5) |
| Preserve existing Studio keymaps / no risky `&kp` identity replacement | **No with the shipped dtsi** (R1); **yes** with a project-local `&kp { compatible = … }` overlay or an own module |
| Correct mid-press | Press/release pairs are stored and preserved across toggles (§5.1); one predicted modifier-refcount edge (R4) needs testing |
| Debounce | Uses `CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE` (R3) |

---

## 7. Reproduction

### 7.1 Revisions

```bash
cd /Users/vvx/toucan2-zmk-build/reference/layout-shift
git log -1 --format='%H %ci %s'; git branch -a; git tag
git log --oneline d569297..HEAD -- src dts tests CMakeLists.txt Kconfig zephyr/module.yml  # empty = code same as last CI run

cd /Users/vvx/toucan2-zmk-build/zmk-ws
git log -1 --format='%H %ci %s'; git tag --points-at HEAD
git describe --tags abb64ba316c29caddc49727ca2cac2f0ed5970c7   # v0.3-40-gabb64ba3
git show abb64ba316c29caddc49727ca2cac2f0ed5970c7:app/west.yml | sed -n '8,12p'
git diff --stat edf5c081 abb64ba3 -- \
  app/include/zmk/hid.h app/include/drivers/behavior.h app/include/zmk/behavior.h \
  app/include/zmk/events/keycode_state_changed.h app/include/dt-bindings/zmk/modifiers.h \
  app/src/behaviors/behavior_key_press.c app/Kconfig.behaviors \
  app/dts/bindings/behaviors/ app/dts/behaviors/

cd /Users/vvx/toucan2-zmk-build/zmk-ws/zephyr
git log -1 --format='%H %ci %s'; cat VERSION

cd /Users/vvx/toucan2-zmk-build/reference/official
git log -1 --format='%H %ci %s'; cat config/west.yml
```

GitHub Actions status (external, read once):

```bash
curl -s 'https://api.github.com/repos/kot149/zmk-layout-shift/actions/workflows/test.yml/runs?per_page=3' \
  | jq '.workflow_runs[] | {run_number, head_branch, head_sha, conclusion, created_at}'
# run 18: head_sha d569297…, conclusion success, 2026-09-12
```

### 7.2 API / coverage greps

```bash
ZMK=/Users/vvx/toucan2-zmk-build/zmk-ws/app
ZEPHYR=/Users/vvx/toucan2-zmk-build/zmk-ws/zephyr
MOD=/Users/vvx/toucan2-zmk-build/reference/layout-shift

# APIs
grep -n "zmk_hid_get_explicit_mods\|zmk_hid_masked_modifiers" $ZMK/include/zmk/hid.h
grep -n "binding_pressed\|binding_released\|parameter_metadata\|get_parameter_metadata\|locality" \
  $ZMK/include/drivers/behavior.h | sed -n '1,20p'
grep -n "raise_zmk_keycode_state_changed_from_encoded" $ZMK/include/zmk/events/keycode_state_changed.h
grep -n "SETTINGS_STATIC_HANDLER_DEFINE" $ZEPHYR/include/zephyr/settings/settings.h
grep -n "define DEVICE_DT_NAME" -A2 $ZEPHYR/include/zephyr/device.h     # label -> device name
grep -n "function(target_sources_ifdef" $ZEPHYR/cmake/modules/extensions.cmake

# behavior identity / Studio local IDs
grep -n "zmk_behavior_get_local_id\|zmk_behavior_find_behavior_name_from_local_id\|behavior_handle_commit" $ZMK/src/behavior.c
grep -n "DEVICE_DT_NAME" $ZMK/include/zmk/keymap.h
grep -n "behavior_local_id\|LAYER_BINDING_SETTINGS_KEY" $ZMK/src/keymap.c
grep -n "list_all_behaviors\|encode_behavior_summaries" $ZMK/src/studio/behavior_subsystem.c
grep -n "zmk_behavior_get_local_id" $ZMK/src/studio/keymap_subsystem.c

# coverage: direct keycode producers / direct mod registration / localities
grep -rn "raise_zmk_keycode_state_changed" $ZMK/src/ | grep -v '\.h:'
grep -rn "zmk_hid_register_mod" $ZMK/src/ | grep -v '\.h:'
grep -rn "\.locality" $ZMK/src/behaviors/ $ZMK/src/pointing/

# omit-if-no-ref mechanics (Zephyr 3.5 dtlib) and tests
grep -n "_is_referenced\|_remove_unreferenced" -B3 -A8 $ZEPHYR/scripts/dts/python-devicetree/src/devicetree/dtlib.py
sed -n '1108,1160p' $ZEPHYR/scripts/dts/python-devicetree/tests/test_dtlib.py
grep -n "ZMK_BEHAVIORS_KEEP_ALL" $ZMKREPO/app/include/dt-bindings/zmk/behaviors.h $ZMKREPO/app/snippets/studio-rpc-usb-uart/snippet.yml
```

### 7.3 DTS-level verification of the two `&kp` integration variants

These commands only preprocess and parse DTS; they are **not** a firmware build.
They were used to verify (a) node merging, (b) that `&kp` keeps its name/params/
display-name in the safe variant, and (c) that the shipped override adds a `label`
and two compatible nodes.

```bash
ZMK=/Users/vvx/toucan2-zmk-build/zmk-ws/app
ZEPHYR=/Users/vvx/toucan2-zmk-build/zmk-ws/zephyr
MOD=/Users/vvx/toucan2-zmk-build/reference/layout-shift
mkdir -p /tmp/dtscheck && cd /tmp/dtscheck

# --- variant A: project-local overlay (safe: no label; single compatible node) ---
cat > safe.dts <<'EOF'
/dts-v1/;
#include <behaviors.dtsi>
#include <dt-bindings/zmk/keys.h>
#include <layout_shift_maps.dtsi>
/ {
    behaviors {
        toggle_ctrl_gui: toggle_ctrl_gui {
            compatible = "zmk,behavior-layout-shift-toggle";
            #binding-cells = <0>;
            display-name = "Toggle Ctrl GUI";
            toggle-mode = "flip";
            layout-maps = <&layout_shift_map_swap_ctrl_cmd>;
        };
    };
    keymap {
        compatible = "zmk,keymap";
        default_layer { bindings = <&kp LCTRL &kp LGUI &kp RCTRL &kp RGUI &toggle_ctrl_gui>; };
    };
};
&kp { compatible = "zmk,behavior-layout-shift-key-press"; };
EOF
clang -E -undef -x assembler-with-cpp -DZMK_BEHAVIORS_KEEP_ALL \
  -I"$ZMK/dts" -I"$ZMK/include" -I"$ZEPHYR/include" -I"$ZEPHYR/dts" -I"$MOD/dts" \
  safe.dts -o safe.pre.dts
dtc -I dts -O dts safe.pre.dts | grep -n -A6 'kp: key_press'
# expect: compatible = "zmk,behavior-layout-shift-key-press";
#         #binding-cells = <0x01>; display-name = "Key Press"; phandle = <0x01>;
#         (NO label property -> DEVICE_DT_NAME = "key_press")

# --- variant B: module's shipped override chain ---
cat > shipped.dts <<'EOF'
/dts-v1/;
#include <behaviors.dtsi>
#include <dt-bindings/zmk/keys.h>
#include <layout_shift_kp_override.dtsi>
&tog_ls { layout-maps = <&layout_shift_map_swap_ctrl_cmd>; };
/ { keymap { compatible = "zmk,keymap";
    default_layer { bindings = <&kp LCTRL &kp LGUI &tog_ls>; }; }; };
EOF
clang -E -undef -x assembler-with-cpp -DZMK_BEHAVIORS_KEEP_ALL \
  -I"$ZMK/dts" -I"$ZMK/include" -I"$ZEPHYR/include" -I"$ZEPHYR/dts" -I"$MOD/dts" \
  shipped.dts -o shipped.pre.dts
dtc -I dts -O dts shipped.pre.dts | grep -n -A8 'key_press\|layout_shift_key_press'
# expect: kp: key_press { … label = "LAYOUT_SHIFT_KEY_PRESS"; … }
#         kpls: layout_shift_key_press { … label = "LAYOUT_SHIFT_KEY_PRESS"; … }
#         original_key_press { … label = "KEY_PRESS"; … }
```

Observed key results (abridged):

- Variant A: exactly one `kp: key_press` with the new compatible,
  `#binding-cells = <0x01>`, `display-name = "Key Press"`, **no** `label`;
  `mt`/`lt`/`gresc`/`sk` bindings still list `<&kp>`; the custom toggle node appears
  with `display-name = "Toggle Ctrl GUI"`; only
  `layout_shift_map_swap_ctrl_cmd` survives of the three maps.
- Variant B: `kp` gains `label = "LAYOUT_SHIFT_KEY_PRESS"`; a second node
  `kpls: layout_shift_key_press` with the same compatible and the same label is
  present; `original_key_press` gains `label = "KEY_PRESS"`.

### 7.4 Module semantics spot-checks

```bash
cd /Users/vvx/toucan2-zmk-build/reference/layout-shift
# press/release pairing, mid-press toggle
cat tests/layout-shift/toggle-mid-press/native_posix_64.keymap
cat tests/layout-shift/toggle-mid-press/keycode_events.snapshot
# swap map behaviour (keycode + embedded mods)
cat tests/layout-shift/swap-ctrl-cmd-standalone/keycode_events.snapshot
cat tests/layout-shift/swap-ctrl-cmd-embedded/keycode_events.snapshot   # LC(A) -> 0x08 (LGUI), LG(A) -> 0x01 (LCTL)
# persistence machinery
sed -n '82,171p' src/layout_shift_map.c
sed -n '25,31p' Kconfig
```

---

## Appendix A — Toucan2-specific integration points checked

- Studio build: `TOUCAN/build.yaml:21-29` enables `snippet: studio-rpc-usb-uart` and
  `-DCONFIG_ZMK_STUDIO=y` for the left (central) half; therefore
  `ZMK_BEHAVIORS_KEEP_ALL` is defined and the Studio RPC/keymap-settings stack is
  compiled (`ZMKREPO/app/snippets/studio-rpc-usb-uart/snippet.yml:4-8`,
  `ZMK/src/studio/Kconfig:32-48`).
- Current keymap uses plain `&kp` for the affected keys: `&kp LCTRL`
  (`TOUCAN/config/toucan.keymap:28`, also `:48`, `:58`), `&kp LGUI` (`:30`, `:40`,
  `:50`, `:60`), so a keycode-routed strategy needs the `&kp` interception (a
  plain `&kpls` migration would require editing every layer and every Studio-saved
  binding).
- Trackpad processors: `TOUCAN/boards/shields/toucan/toucan.dtsi:98-157`; the
  `&kp`-bearing processors are enabled on the central image via
  `TOUCAN/boards/shields/toucan/toucan_left.overlay:46-52`; the right half only
  forwards input over the split (`TOUCAN/boards/shields/toucan/toucan_right.overlay:83-85`).
- `zmk,input-processor-zoom` (zoom gesture → `&kp LG(MINUS)`/`&kp LG(EQUAL)`) comes
  from the external `beekeeb/zmk-input-zoom` project pinned to `main`
  (`TOUCAN/config/west.yml:16-17`); its driver code is not in the provided
  read-only sources → coverage marked unverified in §4 row 16.

## Appendix B — Open items for the build/implementation owner

1. Confirm compile on `edf5c081` in the real build environment (static analysis says
   yes; no firmware build was run here).
2. If adopting the module: verify `DEVICE_DT_NAME(key_press)` is still `key_press`
   in the generated build (`build/zephyr/include/generated/devicetree_generated.h`)
   and that `ZMK` Studio keymap IDs did not change (compare
   `zmk_behavior_get_local_id("key_press")` before/after).
3. Add a `native_posix_64` test for the Shift-held + swapped-Ctrl press/release-order
   case (R4).
4. Decide persistence policy: keep the 60 s debounce (state may be lost on quick
   power-off) or save immediately.
5. Check `zmk-input-zoom`'s behavior-binding invocation once the module source is
   available (or disable the zoom `&kp` bindings on the affected keys).

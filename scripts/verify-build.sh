#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Static verification of one firmware build directory produced by
# scripts/build.sh (or by an equivalent `west build` invocation).
#
# Usage:
#   scripts/verify-build.sh <build-dir>
#
# The script checks the generated Kconfig, devicetree, link flags, ELF symbols
# and UF2 metadata. It does not test the behaviour on hardware.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" -eq 0 ]; then
    "$0" "${repo_dir}/build/toucan_left_zg_studio"
    "$0" "${repo_dir}/build/toucan_right"
    exit 0
fi
build_dir="$1"
python=${PYTHON:-python3}

if [ ! -f "${build_dir}/zephyr/zmk.uf2" ]; then
    echo "ERROR: ${build_dir}/zephyr/zmk.uf2 not found" >&2
    exit 1
fi

"${python}" - "${build_dir}" "${repo_dir}" <<'PYEOF'
import os
import re
import struct
import subprocess
import sys

build_dir, repo_dir = sys.argv[1], sys.argv[2]
failures = []
checks = []


def check(name, condition, detail=""):
    checks.append(name)
    if not condition:
        failures.append((name, detail))


def read(path):
    with open(path, "r", errors="replace") as handle:
        return handle.read()


config = {}
for line in read(os.path.join(build_dir, "zephyr", ".config")).splitlines():
    m = re.match(r"(CONFIG_[A-Z0-9_]+)=(.*)$", line)
    if m:
        config[m.group(1)] = m.group(2)
    else:
        m = re.match(r"# (CONFIG_[A-Z0-9_]+) is not set", line)
        if m:
            config[m.group(1)] = "n"

central = config.get("CONFIG_ZMK_SPLIT_ROLE_CENTRAL") == "y" or config.get(
    "CONFIG_ZMK_SPLIT"
) != "y"
side = "central" if central else "peripheral"

# A valid UF2 address range is insufficient if the application erases settings
# at boot. Require the pinned config to explicitly leave that feature disabled.
check("settings reset on startup is disabled",
      config.get("CONFIG_ZMK_SETTINGS_RESET_ON_START") == "n")

# 1. Module is enabled and configured.
check("CONFIG_ZMK_CG_TOGGLE=y", config.get("CONFIG_ZMK_CG_TOGGLE") == "y")
check(
    "save delay configured",
    config.get("CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS", "1000") == "1000",
    config.get("CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS"),
)

if central:
    check("CONFIG_ZMK_STUDIO=y", config.get("CONFIG_ZMK_STUDIO") == "y")
    check("CONFIG_ZMK_BEHAVIOR_METADATA=y", config.get("CONFIG_ZMK_BEHAVIOR_METADATA") == "y")
    check(
        "behavior local IDs use the persistent settings table",
        config.get("CONFIG_ZMK_BEHAVIOR_LOCAL_ID_TYPE_SETTINGS_TABLE") == "y",
    )
    check("CONFIG_SETTINGS=y", config.get("CONFIG_SETTINGS") == "y")

# 2. Devicetree contains the three behaviors with the expected properties.
dts = read(os.path.join(build_dir, "zephyr", "zephyr.dts"))
blocks = {}
for m in re.finditer(r"(\w+):\s+(\w+)\s*\{([^{}]*)\}", dts):
    label, node, body = m.group(1), m.group(2), m.group(3)
    if 'compatible = "zmk,behavior-cg-toggle"' in body:
        blocks[label] = body

expected = {
    "cg_toggle": ("flip", "Toggle Ctrl GUI"),
    "cg_toggle_on": ("on", "Ctrl GUI Swap On"),
    "cg_toggle_off": ("off", "Ctrl GUI Swap Off"),
}
check("three cg-toggle behavior nodes", len(blocks) == len(expected), str(sorted(blocks)))
for label, (mode, display_name) in expected.items():
    body = blocks.get(label, "")
    check(f'{label} has #binding-cells = <0>', "#binding-cells = < 0x0 >" in body, body)
    check(
        f'{label} has display-name "{display_name}"',
        f'display-name = "{display_name}"' in body,
        body,
    )
    check(f'{label} has toggle-mode "{mode}"', f'toggle-mode = "{mode}"' in body, body)
    check(
        f"{label} is not omit-if-no-ref",
        label in dts,
    )

# 2b. Trackpad pinch is mapped to the OS-aware zoom behaviors.
check(
    "pinch zoom mapped to cg_zoom_out/cg_zoom_in",
    "bindings = < &cg_zoom_out >, < &cg_zoom_in >" in dts,
    "zip_zoom_mapper bindings",
)
for label in ("cg_zoom_in", "cg_zoom_out", "cg_back", "cg_forward",
              "cg_swipe_up", "cg_swipe_right", "cg_swipe_down", "cg_swipe_left"):
    check(f"{label} behavior node present", f"{label}: {label} {{" in dts)

# 2c. Mod-Tap keeps its stock identity and tap/hold policy; only the
# release-based quick tap (200 ms) is added.
if central:
    mt_body = ""
    for m in re.finditer(r"(\w+):\s+(\w+)\s*\{([^{}]*)\}", dts):
        if m.group(1) == "mt":
            mt_body = m.group(3)
    check(
        "mod-tap retains the mod_tap device name",
        re.search(r"mt:\s+mod_tap\s*\{", dts) is not None,
        mt_body or "no mt node",
    )
    check("mod-tap retains stock compatible", 'compatible = "zmk,behavior-hold-tap"' in mt_body)
    check("mod-tap uses stock hold-preferred", 'flavor = "hold-preferred"' in mt_body)
    check("mod-tap tapping term is 200 ms", "tapping-term-ms = < 0xc8 >" in mt_body)
    check("mod-tap quick-tap term is 200 ms", "quick-tap-ms = < 0xc8 >" in mt_body, mt_body)
    for prop in ("require-prior-idle-ms", "retro-tap", "hold-while-undecided",
                 "hold-trigger-key-positions"):
        check(f"mod-tap does not set {prop}", prop not in mt_body, mt_body)
    check("no duplicate custom hold-tap compatible", '"zmk,behavior-hold-tap-qmk"' not in dts)
    lt = re.search(r"lt:\s+layer_tap\s*\{([^{}]*)\}", dts)
    lt_body = lt.group(1) if lt else ""
    check("layer-tap keeps upstream settings",
          'compatible = "zmk,behavior-hold-tap"' in lt_body
          and 'flavor = "tap-preferred"' in lt_body
          and "tapping-term-ms = < 0xc8 >" in lt_body
          and "quick-tap-ms" not in lt_body, lt_body)

# 3. Link wrapper and ELF content.
ninja = read(os.path.join(build_dir, "build.ninja"))
if central:
    hold_tap_objects = re.findall(r"^build ([^:]*behavior_hold_tap[^:]*\.c\.obj):", ninja, re.M)
    check("exactly one hold-tap object, built from this repository",
          len(hold_tap_objects) == 1 and
          hold_tap_objects[0].endswith("/src/behavior_hold_tap_qmk.c.obj"),
          str(hold_tap_objects))
    split_central_objects = re.findall(
        r"^build ([^:]*(?:split/bluetooth/central|split_bt_central_vmk)\.c\.obj):", ninja, re.M
    )
    check("split BLE central object built from this repository",
          len(split_central_objects) == 1 and
          split_central_objects[0].endswith("/src/split_bt_central_vmk.c.obj"),
          str(split_central_objects))
    # The wrapper flags are only added on the half that builds HID reports.
    check(
        "--wrap=zmk_hid_get_keyboard_report on the link line",
        "--wrap=zmk_hid_get_keyboard_report" in ninja,
    )
    check(
        "--wrap=zmk_hid_get_boot_report on the link line",
        "--wrap=zmk_hid_get_boot_report" in ninja,
    )
    check(
        "no input relay wrap flag on the central link line",
        "--wrap=zmk_split_peripheral_report_event" not in ninja,
    )
else:
    split_peripheral_objects = re.findall(
        r"^build ([^:]*(?:split/bluetooth/peripheral|split_bt_peripheral_vmk)\.c\.obj):", ninja, re.M
    )
    check("split BLE peripheral object built from this repository",
          len(split_peripheral_objects) == 1 and
          split_peripheral_objects[0].endswith("/src/split_bt_peripheral_vmk.c.obj"),
          str(split_peripheral_objects))
    check(
        "no HID wrap flags on the peripheral link line",
        "--wrap=zmk_hid_get_keyboard_report" not in ninja,
    )
    check(
        "--wrap=zmk_split_peripheral_report_event on the link line",
        "--wrap=zmk_split_peripheral_report_event" in ninja,
    )

elf = os.path.join(build_dir, "zephyr", "zmk.elf")
cmake_cache = {}
cache_path = os.path.join(build_dir, "CMakeCache.txt")
if os.path.isfile(cache_path):
    for line in read(cache_path).splitlines():
        m = re.match(r"^([A-Za-z0-9_]+):[^=]*=(.*)$", line)
        if m:
            cmake_cache[m.group(1)] = m.group(2).strip()

nm = os.environ.get("NM") or cmake_cache.get("CMAKE_NM") or "nm"
try:
    symbols = subprocess.run(
        [nm, elf], capture_output=True, text=True, check=True
    ).stdout
except (OSError, subprocess.CalledProcessError):
    symbols = ""

objdump = (
    os.environ.get("OBJDUMP")
    or cmake_cache.get("CMAKE_OBJDUMP")
    or re.sub(r"nm$", "objdump", nm)
)


def calls_of(function):
    try:
        text = subprocess.run([objdump, "-d", f"--disassemble={function}", elf],
                              capture_output=True, text=True, check=True).stdout
    except (OSError, subprocess.CalledProcessError):
        return None
    return re.findall(r"\tb(?:l(?:\.w)?|\.[wn])?\s+[0-9a-f]+ <([^>+]+)>", text)


if central:
    defined = {name: int(addr, 16) for addr, kind, name in
               re.findall(r"^([0-9a-fA-F]+)\s+([a-zA-Z])\s+(\S+)$", symbols, re.M)}
    check("shared hold-tap listener is linked", "behavior_hold_tap_listener" in defined)
    check("no second hold-tap listener is linked", "behavior_hold_tap_qmk_listener" not in defined)
    hold_sub = defined.get("zmk_event_sub_behavior_hold_tapzmk_position_state_changed")
    keymap_sub = defined.get("zmk_event_sub_keymapzmk_position_state_changed")
    check("hold-tap observes positions before keymap",
          hold_sub is not None and keymap_sub is not None and hold_sub < keymap_sub)
    check(
        "wrapped HID getter present in ELF",
        "__wrap_zmk_hid_get_keyboard_report" in symbols,
    )
    check(
        "cg_toggle state symbol present in ELF",
        "cg_toggle_is_enabled" in symbols,
    )
    endpoints = ((1 if config.get("CONFIG_ZMK_USB") == "y" else 0)
                 + int(config.get("CONFIG_BT_MAX_PAIRED", "0"))
                 - int(config.get("CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS", "0")))
    check("six endpoints (USB + five BLE profiles), as the host tests assume",
          config.get("CONFIG_ZMK_BLE") == "y" and endpoints == 6, str(endpoints))
    check("two-finger double tap processor is linked on the central half",
          "ip_double_tap_handle_event" in defined and "ip_double_tap_window_closed" in defined)
    check("two-finger double tap is wired: right click, then smart zoom, macOS only",
          re.search(r"two_finger_double_tap\s*\{[^}]*compatible = \"zmk,input-processor-double-tap\";"
                    r"[^}]*bindings = < &mkp 0x2 >, < &cg_smart_zoom >;[^}]*require-cg-swap;", dts, re.S)
          is not None)
    check("the trackpad listener runs the double tap processor",
          re.search(r"input-processors = <[^;]*&two_finger_double_tap[^;]*;", dts) is not None)
    check("zip_xy_scaler uses 1:1 (avoids int16_t overflow on merged deltas)",
          "< &zip_xy_scaler 0x1 0x1 >" in dts and "&zip_xy_scaler 0x64 0x64" not in dts)
    check("central split event queue sized for trackpad bursts (>= 64)",
          int(config.get("CONFIG_ZMK_SPLIT_BLE_CENTRAL_POSITION_QUEUE_SIZE", "0")) >= 64,
          config.get("CONFIG_ZMK_SPLIT_BLE_CENTRAL_POSITION_QUEUE_SIZE"))
    check("central input queue sized for trackpad bursts (>= 64)",
          int(config.get("CONFIG_INPUT_QUEUE_MAX_MSGS", "0")) >= 64,
          config.get("CONFIG_INPUT_QUEUE_MAX_MSGS"))
    check("central BLE TX buffers expanded (>= 16)",
          int(config.get("CONFIG_BT_BUF_ACL_TX_COUNT", "0")) >= 16
          and int(config.get("CONFIG_BT_L2CAP_TX_BUF_COUNT", "0")) >= 16
          and int(config.get("CONFIG_BT_CONN_TX_MAX", "0")) >= 16)
    check("split central reconnect retry handlers present in ELF",
          "scan_retry_work_cb" in defined and "discover_retry_work_cb" in defined
          and "split_central_pos_subscribe_cb" in defined
          and "split_central_input_subscribe_cb" in defined)
    check(
        "CONFIG_BT_ATT_RETRY_ON_SEC_ERR=n (avoids Zephyr 3.5 att_error_rsp wedge)",
        config.get("CONFIG_BT_ATT_RETRY_ON_SEC_ERR") == "n",
        config.get("CONFIG_BT_ATT_RETRY_ON_SEC_ERR"),
    )
    att_error_calls = calls_of("att_error_rsp")
    check(
        "att_error_rsp calls att_handle_rsp on ATT error responses",
        att_error_calls is not None and "att_handle_rsp" in att_error_calls,
        str(att_error_calls),
    )
    check(
        "att_error_rsp does not call k_work_cancel_delayable (retry path compiled out)",
        att_error_calls is not None and "k_work_cancel_delayable" not in att_error_calls,
        str(att_error_calls),
    )
    check(
        "Ctrl/GUI swap state is kept per endpoint on the central half",
        "cg_toggle_endpoint_states" in defined and "cg_toggle_endpoint_states_known" in defined,
    )
    check(
        "settings save handler present in ELF",
        "cg_toggle_save_work_handler" in symbols,
    )
    check(
        "deep-sleep flush listener present in ELF",
        "cg_toggle_activity_listener" in symbols,
    )
    check("no input event relay on the central half",
          config.get("CONFIG_TOUCAN_SPLIT_INPUT_RELAY") != "y"
          and "__wrap_zmk_split_peripheral_report_event" not in symbols)
    if config.get("CONFIG_VMK_SPLIT_DISCONNECT_GUARD") == "y":
        check("disconnect input guard wrap flag on central link line",
              "--wrap=zmk_input_split_report_peripheral_event" in ninja)
        check("disconnect input guard symbols present in ELF",
              "__wrap_zmk_input_split_report_peripheral_event" in defined
              and "split_input_guard_drain_all" in defined)
    if config.get("CONFIG_VMK_WATCHDOG") == "y":
        check("hardware watchdog enabled on central",
              config.get("CONFIG_WATCHDOG") == "y" and "vmk_watchdog_init" in symbols)
else:
    peripheral_symbols = {name: kind for _, kind, name in
                          re.findall(r"^([0-9a-fA-F]+)\s+([a-zA-Z])\s+(\S+)$", symbols, re.M)}
    check("CONFIG_TOUCAN_SPLIT_INPUT_RELAY=y",
          config.get("CONFIG_TOUCAN_SPLIT_INPUT_RELAY") == "y")
    check("input event relay queue size configured (>= 8)",
          int(config.get("CONFIG_TOUCAN_SPLIT_INPUT_RELAY_QUEUE_SIZE", "0")) >= 8,
          config.get("CONFIG_TOUCAN_SPLIT_INPUT_RELAY_QUEUE_SIZE"))
    check("peripheral input queue sized for trackpad bursts (>= 64)",
          int(config.get("CONFIG_INPUT_QUEUE_MAX_MSGS", "0")) >= 64,
          config.get("CONFIG_INPUT_QUEUE_MAX_MSGS"))
    check("peripheral BLE connection pool has reconnect headroom (>= 2)",
          int(config.get("CONFIG_BT_MAX_CONN", "0")) >= 2,
          config.get("CONFIG_BT_MAX_CONN"))
    check("split peripheral advertising retry handler present in ELF",
          "advertising_cb" in peripheral_symbols and "adv_retry_delay_ms" in peripheral_symbols)
    tps43_match = re.search(r"tps43_trackpad:\s*trackpad@74\s*\{([^}]*)\}", dts, re.S)
    tps43_body = tps43_match.group(1) if tps43_match else ""
    idle_touch_match = re.search(r"timeout-idle-touch\s*=\s*<\s*0x([0-9a-f]+)\s*>;", tps43_body)
    idle_touch_sec = int(idle_touch_match.group(1), 16) if idle_touch_match else None
    check("TPS43 timeout-idle-touch configured for fast ghost-touch recovery (1..15 s)",
          idle_touch_sec is not None and 1 <= idle_touch_sec <= 15,
          str(idle_touch_sec))
    if config.get("CONFIG_VMK_WATCHDOG") == "y":
        check("hardware watchdog enabled on peripheral",
              config.get("CONFIG_WATCHDOG") == "y" and "vmk_watchdog_init" in symbols)
    check("input events are relayed over the Bluetooth split transport",
          config.get("CONFIG_ZMK_SPLIT_BLE") == "y" and config.get("CONFIG_ZMK_INPUT_SPLIT") == "y")
    check("input event relay is linked on the peripheral half",
          all(name in peripheral_symbols for name in (
              "__wrap_zmk_split_peripheral_report_event", "zmk_split_peripheral_report_event",
              "relay_send_work_cb", "relay_work_q", "split_input_queue_push")),
          str(sorted(n for n in peripheral_symbols if "relay" in n or "split_input" in n)))
    # The call in ZMK's input_split.c must go to the relay and nowhere else;
    # the relay's thread is then the only caller of the real function for
    # input events.
    handlers = sorted(n for n in peripheral_symbols if re.fullmatch(r"split_input_handler_\d+", n))
    check("the peripheral half has an input split handler", len(handlers) >= 1, str(handlers))
    for handler in handlers:
        handler_calls = calls_of(handler)
        check(f"{handler} calls the relay, not the transport",
              handler_calls is not None
              and "__wrap_zmk_split_peripheral_report_event" in handler_calls
              and "zmk_split_peripheral_report_event" not in handler_calls,
              str(handler_calls))
    sender_calls = calls_of("relay_send_work_cb")
    check("the relay's thread calls the transport",
          sender_calls is not None and "zmk_split_peripheral_report_event" in sender_calls,
          str(sender_calls))
    check("Zephyr's input thread is in use, as the relay assumes",
          config.get("CONFIG_INPUT_MODE_THREAD") == "y")
    check(
        "no HID report wrapper on the peripheral half",
        "__wrap_zmk_hid_get_keyboard_report" not in symbols,
    )
    check("no double tap processor on the peripheral half",
          "ip_double_tap_handle_event" not in symbols)
    check(
        "no per-endpoint Ctrl/GUI swap state on the peripheral half",
        "cg_toggle_endpoint_states" not in symbols and "cg_toggle_state" in symbols,
    )
    check(
        "behavior driver is compiled on the peripheral half",
        "cg_toggle_driver_api" in symbols,
    )

# 4. UF2 metadata and flash layout.
uf2_path = os.path.join(build_dir, "zephyr", "zmk.uf2")
data = open(uf2_path, "rb").read()
magic0, magic1, flags, addr, payload_size = struct.unpack("<IIIII", data[:20])
check("UF2 magic", magic0 == 0x0A324655 and magic1 == 0x9E5D5157, hex(magic0))
check("UF2 consists of complete blocks", bool(data) and len(data) % 512 == 0)
family = struct.unpack("<I", data[28:32])[0]
check("nRF52840 UF2 family ID", family == 0xADA52840, hex(family))

blocks_count = len(data) // 512
payload_end = 0
payload_ranges = []
block_headers_valid = True
for i in range(blocks_count):
    block = data[i * 512 : (i + 1) * 512]
    block_addr = struct.unpack("<I", block[12:16])[0]
    block_payload = struct.unpack("<I", block[16:20])[0]
    header = struct.unpack("<8I", block[:32])
    block_headers_valid &= (header[0] == 0x0A324655 and header[1] == 0x9E5D5157
                            and header[2] == 0x2000 and 0 < block_payload <= 476
                            and header[5] == i and header[6] == blocks_count
                            and header[7] == 0xADA52840
                            and struct.unpack("<I", block[-4:])[0] == 0x0AB16F30)
    payload_ranges.append((block_addr, block_addr + block_payload))
    payload_end = max(payload_end, block_addr + block_payload)
check("all UF2 block headers/indices/family IDs valid", block_headers_valid)

partitions = {}
for m in re.finditer(r"partition@[0-9a-f]+ \{\s*label = \"([^\"]+)\";\s*reg = < 0x([0-9a-f]+) 0x([0-9a-f]+) >;", dts):
    partitions[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))

check("application partition exists", "code_partition" in partitions)
check("settings/storage partition exists", "storage" in partitions)
if "code_partition" in partitions:
    code_start, code_size = partitions["code_partition"]
    check("UF2 starts at the code partition", addr == code_start, f"{hex(addr)} != {hex(code_start)}")
    check(
        "UF2 payload fits in the code partition",
        all(code_start <= start < end <= code_start + code_size for start, end in payload_ranges),
        f"{hex(payload_end)} > {hex(code_start + code_size)}",
    )
    ui = os.environ.get("UF2_INFO", "")
    if ui:
        with open(ui, "w") as handle:
            handle.write(f"side={side}\n")
            handle.write(f"uf2={os.environ.get('UF2_NAME', os.path.basename(uf2_path))}\n")
            handle.write(f"size={len(data)}\n")
            handle.write(f"family=0x{family:08X}\n")
            handle.write(f"flash_start=0x{addr:08X}\n")
            handle.write(f"flash_end=0x{payload_end:08X}\n")
            handle.write(f"code_partition=0x{code_start:08X}+0x{code_size:X}\n")

if "storage" in partitions:
    storage_start, storage_size = partitions["storage"]
    check(
        "UF2 does not touch the settings/storage partition",
        all(end <= storage_start or start >= storage_start + storage_size
            for start, end in payload_ranges),
        f"{hex(payload_end)} > {hex(storage_start)}",
    )

# 5. Embedded browser-patchable UF2 configuration block.
if config.get("CONFIG_VMK_UF2_CONFIG") == "y":
    import zlib

    check("VMK UF2 config block symbol present in ELF", "vmk_uf2_config_block" in symbols)
    segs = []
    for i in range(blocks_count):
        blk = data[i * 512 : (i + 1) * 512]
        b_addr = struct.unpack("<I", blk[12:16])[0]
        b_size = struct.unpack("<I", blk[16:20])[0]
        segs.append((b_addr, blk[32 : 32 + b_size]))
    segs.sort(key=lambda s: s[0])
    flash_runs = []
    for b_addr, payload in segs:
        if flash_runs and flash_runs[-1][1] == b_addr:
            flash_runs[-1][2].extend(payload)
            flash_runs[-1][1] += len(payload)
        else:
            flash_runs.append([b_addr, b_addr + len(payload), bytearray(payload)])
    cfg_matches = []
    for r_start, _r_end, r_bytes in flash_runs:
        pos = 0
        while True:
            idx = r_bytes.find(b"VMKCFG1\x00", pos)
            if idx < 0:
                break
            pos = idx + 1
            if idx + 96 <= len(r_bytes) and r_bytes[idx + 88 : idx + 96] == b"1GFCKMV\x00":
                cfg_matches.append((r_start + idx, bytes(r_bytes[idx : idx + 96])))
    check("exactly one VMK UF2 config block embedded in UF2", len(cfg_matches) == 1, str(len(cfg_matches)))
    if len(cfg_matches) == 1:
        _cfg_addr, cfg_blob = cfg_matches[0]
        fmt_v, blk_sz, brd_id, fam_id, half_role, schema_v = struct.unpack_from("<HHIIHH", cfg_blob, 8)
        board_tag = cfg_blob[28:44]
        stored_crc = struct.unpack_from("<I", cfg_blob, 84)[0]
        expected_crc = zlib.crc32(cfg_blob[:84]) & 0xFFFFFFFF
        expected_role = 1 if central else 2
        check(
            "VMK UF2 config block guards match board/family/version/role",
            fmt_v == 1 and blk_sz == 96 and brd_id == 0x54434E32 and fam_id == 0xADA52840
            and schema_v == 1 and half_role == expected_role and board_tag == b"toucan2-xiao\x00\x00\x00\x00",
            f"fmt={fmt_v} sz={blk_sz} brd=0x{brd_id:08X} fam=0x{fam_id:08X} role={half_role} schema={schema_v}",
        )
        check(
            "VMK UF2 config block CRC-32 is stamped and valid",
            stored_crc != 0 and stored_crc == expected_crc,
            f"stored=0x{stored_crc:08X} expected=0x{expected_crc:08X}",
        )

print(f"verifying {build_dir} ({side})")
failed_names = {name for name, _ in failures}
for name in checks:
    if name not in failed_names:
        print(f"  ok: {name}")
if failures:
    print()
    for name, detail in failures:
        print(f"  FAIL: {name} {detail}")
    print(f"\n{len(failures)} check(s) failed")
    sys.exit(1)
print(f"\nall {len(checks)} checks passed")
PYEOF

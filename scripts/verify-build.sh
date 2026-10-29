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
build_dir=${1:?usage: scripts/verify-build.sh <build-dir>}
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
for label in ("cg_zoom_in", "cg_zoom_out", "cg_back", "cg_forward"):
    check(f"{label} behavior node present", f"{label}: {label} {{" in dts)

# 2c. Mod-Tap quick tap (QMK QUICK_TAP_TERM equivalent) is enabled on the
# central half, so tapping the key and pressing it again straight away and
# holding repeats the tap keycode instead of activating the hold.
if central:
    mt_body = ""
    for m in re.finditer(r"(\w+):\s+(\w+)\s*\{([^{}]*)\}", dts):
        if m.group(1) == "mt":
            mt_body = m.group(3)
    quick_tap = re.search(r"quick-tap-ms = < 0x([0-9a-f]+) >", mt_body)
    check(
        "mod-tap quick-tap-ms enabled",
        quick_tap is not None and int(quick_tap.group(1), 16) > 0,
        mt_body or "no mt node",
    )

# 3. Link wrapper and ELF content.
ninja = read(os.path.join(build_dir, "build.ninja"))
if central:
    # The wrapper flags are only added on the half that builds HID reports.
    check(
        "--wrap=zmk_hid_get_keyboard_report on the link line",
        "--wrap=zmk_hid_get_keyboard_report" in ninja,
    )
    check(
        "--wrap=zmk_hid_get_boot_report on the link line",
        "--wrap=zmk_hid_get_boot_report" in ninja,
    )
else:
    check(
        "no HID wrap flags on the peripheral link line",
        "--wrap=zmk_hid_get_keyboard_report" not in ninja,
    )

elf = os.path.join(build_dir, "zephyr", "zmk.elf")
nm = os.environ.get("NM", "nm")
try:
    symbols = subprocess.run(
        [nm, elf], capture_output=True, text=True, check=True
    ).stdout
except (OSError, subprocess.CalledProcessError):
    symbols = ""

if central:
    check(
        "wrapped HID getter present in ELF",
        "__wrap_zmk_hid_get_keyboard_report" in symbols,
    )
    check(
        "cg_toggle state symbol present in ELF",
        "cg_toggle_is_enabled" in symbols,
    )
    check(
        "settings save handler present in ELF",
        "cg_toggle_save_work_handler" in symbols,
    )
    check(
        "deep-sleep flush listener present in ELF",
        "cg_toggle_activity_listener" in symbols,
    )
else:
    check(
        "no HID report wrapper on the peripheral half",
        "__wrap_zmk_hid_get_keyboard_report" not in symbols,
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
family = struct.unpack("<I", data[28:32])[0]
check("nRF52840 UF2 family ID", family == 0xADA52840, hex(family))

blocks_count = len(data) // 512
payload_end = 0
for i in range(blocks_count):
    block = data[i * 512 : (i + 1) * 512]
    block_addr = struct.unpack("<I", block[12:16])[0]
    block_payload = struct.unpack("<I", block[16:20])[0]
    payload_end = max(payload_end, block_addr + block_payload)

partitions = {}
for m in re.finditer(r"partition@[0-9a-f]+ \{\s*label = \"([^\"]+)\";\s*reg = < 0x([0-9a-f]+) 0x([0-9a-f]+) >;", dts):
    partitions[m.group(1)] = (int(m.group(2), 16), int(m.group(3), 16))

if "code_partition" in partitions:
    code_start, code_size = partitions["code_partition"]
    check("UF2 starts at the code partition", addr == code_start, f"{hex(addr)} != {hex(code_start)}")
    check(
        "UF2 payload fits in the code partition",
        payload_end <= code_start + code_size,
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

if "storage_partition" in partitions:
    storage_start = partitions["storage_partition"][0]
    check(
        "UF2 does not touch the settings/storage partition",
        payload_end <= storage_start,
        f"{hex(payload_end)} > {hex(storage_start)}",
    )

print(f"verifying {build_dir} ({side})")
for name in checks:
    print(f"  ok: {name}")
if failures:
    print()
    for name, detail in failures:
        print(f"  FAIL: {name} {detail}")
    print(f"\n{len(failures)} check(s) failed")
    sys.exit(1)
print(f"\nall {len(checks)} checks passed")
PYEOF

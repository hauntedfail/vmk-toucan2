#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Build the Toucan2 firmware (left with ZMK Studio, right) with the
# "Toggle Ctrl GUI" module in this repository.
#
# Requirements:
#   - west in PATH, with an initialised ZMK v0.3 workspace
#   - ZMK_APP pointing at <workspace>/app (the ZMK application directory)
#   - a Zephyr SDK and host toolchain usable by that workspace
#     (on macOS the helpers in docs/INSTALL.md describe the setup)
#
# Usage:
#   ZMK_APP=/path/to/zmk-workspace/app scripts/build.sh
#
# Environment:
#   ZMK_APP          path to the ZMK application directory (required)
#   BUILD_DIR        build directory (default: <repo>/build)
#   DIST_DIR         output directory for UF2 files (default: <repo>/dist)
#   WEST             west executable (default: west)
set -eu

# Hermes / host Python overrides can break Zephyr's nanopb protobuf imports.
unset PYTHONPATH

# Zephyr 3.5's FindZephyr-sdk.cmake fails under CMake >= 4.x if
# ZEPHYR_TOOLCHAIN_VARIANT is unset.
export ZEPHYR_TOOLCHAIN_VARIANT="${ZEPHYR_TOOLCHAIN_VARIANT:-zephyr}"
if [ -z "${ZEPHYR_SDK_INSTALL_DIR:-}" ]; then
    for candidate in \
        "${HOME}/toucan2-zmk-build/sdk"/zephyr-sdk-* \
        "${HOME}/zephyr"/zephyr-sdk-*; do
        if [ -d "${candidate}" ]; then
            export ZEPHYR_SDK_INSTALL_DIR="${candidate}"
            break
        fi
    done
fi

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${ZMK_APP:?set ZMK_APP to the ZMK application directory (the one containing west.yml)}"
build_root="${BUILD_DIR:-${repo_dir}/build}"
dist_dir="${DIST_DIR:-${repo_dir}/dist}"
west_bin="${WEST:-west}"
config_dir="${repo_dir}/config"

if [ ! -f "${ZMK_APP}/west.yml" ]; then
    echo "ZMK_APP does not look like a ZMK application directory: ${ZMK_APP}" >&2
    exit 1
fi

# west build must run inside the workspace that contains ZMK_APP.
workspace_dir=$(CDPATH= cd -- "${ZMK_APP}/.." && pwd)
cd "${workspace_dir}"

mkdir -p "${build_root}" "${dist_dir}"

build_half() {
    name="$1"
    shield="$2"
    snippet="$3"
    shift 3

    echo "==> building ${name} (${shield})"
    if [ -n "${snippet}" ]; then
        "${west_bin}" build -p -s "${ZMK_APP}" -d "${build_root}/${name}" \
            -b seeeduino_xiao_ble -S "${snippet}" -- \
            -DSHIELD="${shield}" \
            -DZMK_CONFIG="${config_dir}" \
            -DZMK_EXTRA_MODULES="${repo_dir}" "$@"
    else
        "${west_bin}" build -p -s "${ZMK_APP}" -d "${build_root}/${name}" \
            -b seeeduino_xiao_ble -- \
            -DSHIELD="${shield}" \
            -DZMK_CONFIG="${config_dir}" \
            -DZMK_EXTRA_MODULES="${repo_dir}" "$@"
    fi

    uf2="${build_root}/${name}/zephyr/zmk.uf2"
    if [ ! -f "${uf2}" ]; then
        echo "UF2 not found for ${name}: ${uf2}" >&2
        exit 1
    fi

    cp "${uf2}" "${dist_dir}/${name}.uf2"
    # Store the checksum with the file name only, so `shasum -c` / `sha256sum -c`
    # work from any directory that contains the file.
    (
        cd "${dist_dir}"
        sha256sum "${name}.uf2" > "${name}.uf2.sha256" 2>/dev/null ||
            shasum -a 256 "${name}.uf2" > "${name}.uf2.sha256"
    )
    echo "==> ${dist_dir}/${name}.uf2"
}

# Left half: central, display, ZMK Studio over USB CDC-ACM (matches the
# official build.yaml entry).
build_half toucan_left_zg_studio "toucan_left rgbled_adapter nice_view_gem" \
    "studio-rpc-usb-uart" -DCONFIG_ZMK_STUDIO=y

# Right half: peripheral, trackpad.
build_half toucan_right "toucan_right rgbled_adapter" ""

echo "Done."

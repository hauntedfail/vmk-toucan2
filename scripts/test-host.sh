#!/bin/sh
# SPDX-License-Identifier: MIT
#
# Host unit tests for the Toucan2 module.
#
# These tests do not need Zephyr; they compile the real modifier exchange
# header and the real HID report wrapper against small stubs. Run from the
# repository root:
#
#   scripts/test-host.sh
#
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/host-tests"
cc="${CC:-cc}"

mkdir -p "${build_dir}"

common_flags="-std=c11 -Wall -Wextra -Werror -O2
  -DCONFIG_ZMK_SPLIT=0
  -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=1
  -I${repo_dir}/tests/host/stubs
  -I${repo_dir}/src"

# 1. Pure modifier exchange logic.
# shellcheck disable=SC2086
${cc} ${common_flags} \
    "${repo_dir}/tests/host/test_cg_toggle.c" \
    -o "${build_dir}/test_cg_toggle"
"${build_dir}/test_cg_toggle"

# 2. HID report wrapper (src/cg_toggle_report.c compiled for real).
# shellcheck disable=SC2086
${cc} ${common_flags} \
    "${repo_dir}/tests/host/test_cg_toggle_report.c" \
    "${repo_dir}/src/cg_toggle_report.c" \
    -o "${build_dir}/test_cg_toggle_report"
"${build_dir}/test_cg_toggle_report"

# 3. Per-endpoint Ctrl/GUI swap state (src/cg_toggle.c compiled for real, as
# the central half and as the peripheral half).
"${repo_dir}/scripts/test-cg-toggle.sh"

# 4. Keys sent by pinch zoom and browser navigation (src/cg_zoom.c and
# src/cg_nav.c compiled for real against ZMK's own key macros; needs ZMK_APP).
"${repo_dir}/scripts/test-cg-keys.sh"

# 5. Two-finger double tap on the trackpad (src/input_processor_double_tap.c
# compiled for real).
"${repo_dir}/scripts/test-double-tap.sh"

# 5b. Hold-tap resolver (src/behavior_hold_tap_qmk.c compiled for real). With
# ZMK_APP set it is also compared against the upstream ZMK resolver.
"${repo_dir}/scripts/test-hold-tap.sh"

# 5c. Trackpad events on the peripheral half: the queue and the relay to the
# central half (src/split_input_queue.c and src/split_input_relay.c compiled
# for real).
"${repo_dir}/scripts/test-split-input.sh"

# 5d. Central-side peripheral disconnect input guard (src/split_input_guard.c
# and src/split_input_guard_state.c compiled for real).
"${repo_dir}/scripts/test-split-input-guard.sh"

# 5d2. Split BLE central/peripheral reconnect hardening (src/split_bt_central_vmk.c
# and src/split_bt_peripheral_vmk.c compiled for real).
"${repo_dir}/scripts/test-split-reconnect.sh"

# 5e. Flash-resident UF2 config block validation and runtime consumer wiring.
"${repo_dir}/scripts/test-uf2-config.sh"

# 6. macOS pinch helper (host/macos): unit tests and the built app's
# self-test. Skips itself where there is no Swift compiler.
"${repo_dir}/scripts/test-host-app.sh"

echo "PASS: all host unit tests"

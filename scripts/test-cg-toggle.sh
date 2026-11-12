#!/bin/sh
# SPDX-License-Identifier: MIT
# Execute the real Ctrl/GUI swap state (src/cg_toggle.c) and report wrapper
# (src/cg_toggle_report.c) on a mocked platform, once built as the central half
# and once as the peripheral half.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/cg-toggle-tests"
cc="${CC:-cc}"

# The force-included host_platform.h supplies the ABI; empty headers satisfy
# the production #include lines. Kept apart from tests/host/stubs.
for header in \
    zephyr/device.h zephyr/init.h zephyr/kernel.h zephyr/logging/log.h \
    zephyr/settings/settings.h drivers/behavior.h zmk/behavior.h \
    zmk/endpoints.h zmk/event_manager.h zmk/events/activity_state_changed.h zmk/hid.h \
    dt-bindings/zmk/hid_usage_pages.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done

# Optional sanitizer flags, e.g.:
# CG_TOGGLE_CFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
# Flags are intentionally word-split; all filesystem paths remain quoted.
run_suite() {
    label="$1"
    output="${build_dir}/test_cg_toggle_endpoints_${label}"
    shift
    # shellcheck disable=SC2086
    "${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 \
        ${CG_TOGGLE_CFLAGS:-} \
        -I"${build_dir}/stubs" \
        -I"${repo_dir}/src" \
        -include "${repo_dir}/tests/cg-toggle/host_platform.h" \
        "$@" \
        "${repo_dir}/tests/cg-toggle/test_cg_toggle_endpoints.c" \
        -o "${output}"

    # A fresh process per case resets every production static.
    passed=0
    failed=0
    for test_case in $("${output}" --list); do
        if "${output}" "${test_case}"; then
            passed=$((passed + 1))
        else
            failed=$((failed + 1))
        fi
    done
    printf 'cg-toggle %s: %s passed, %s failed (real C, mocked platform)\n' \
        "${label}" "${passed}" "${failed}"
    test "${passed}" -gt 0 && test "${failed}" -eq 0
}

run_suite central -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=1
run_suite peripheral -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=0

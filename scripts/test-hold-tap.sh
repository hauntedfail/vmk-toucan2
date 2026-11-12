#!/bin/sh
# SPDX-License-Identifier: MIT
# Execute the real shared hold-tap C resolver on a deterministic mocked platform.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/hold-tap-tests"
cc="${CC:-cc}"

# Keep these stubs entirely separate from tests/host/stubs. The force-included
# host_platform.h supplies the ABI; empty headers satisfy production includes.
for header in \
    zephyr/device.h zephyr/kernel.h zephyr/logging/log.h \
    drivers/behavior.h dt-bindings/zmk/keys.h \
    zmk/keys.h zmk/behavior.h zmk/matrix.h zmk/endpoints.h \
    zmk/event_manager.h zmk/events/position_state_changed.h \
    zmk/events/keycode_state_changed.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done

# Optional sanitizer flags, e.g.:
# HOLD_TAP_CFLAGS='-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer'
# Flags are intentionally word-split; all filesystem paths remain quoted.
compile() {
    output="$1"
    shift
    # shellcheck disable=SC2086
    "${cc}" -std=gnu11 -Wall -Wextra -Werror -O2 ${HOLD_TAP_CFLAGS:-} \
        -I"${build_dir}/stubs" \
        -include "${repo_dir}/tests/hold-tap/host_platform.h" \
        "$@" \
        "${repo_dir}/tests/hold-tap/test_hold_tap.c" \
        -o "${output}"
}
compile "${build_dir}/test_hold_tap"

# A fresh process per case resets every production static, including function-
# local init guards and future state fields, without test-only production hooks.
cases=$("${build_dir}/test_hold_tap" --list)
passed=0
failed=0
for test_case in ${cases}; do
    if "${build_dir}/test_hold_tap" "${test_case}"; then
        passed=$((passed + 1))
    else
        failed=$((failed + 1))
    fi
done
printf 'hold-tap host tests: %s passed, %s failed (real C, mocked platform)\n' \
    "${passed}" "${failed}"
test "${passed}" -gt 0 && test "${failed}" -eq 0

# Random input with quick tap enabled: nothing may stay held, no resolver error.
seeds="${HOLD_TAP_FUZZ_SEEDS:-500}"
seed=1
while [ "${seed}" -le "${seeds}" ]; do
    HOLD_TAP_FUZZ_SEED="${seed}" HOLD_TAP_FUZZ_QUICK=1 "${build_dir}/test_hold_tap" fuzz || {
        echo "FAIL: fuzz seed ${seed} (quick tap enabled)" >&2
        exit 1
    }
    seed=$((seed + 1))
done
echo "hold-tap fuzz: ${seeds} random sequences leave nothing held (quick tap enabled)"

# Differential run against pristine upstream ZMK. With quick tap disabled the
# shipped resolver must emit exactly the events upstream emits, at the same
# times: the ordinary tap/hold decision is untouched.
upstream="${ZMK_APP:+${ZMK_APP}/src/behaviors/behavior_hold_tap.c}"
if [ -n "${upstream}" ] && [ -f "${upstream}" ]; then
    compile "${build_dir}/test_hold_tap_upstream" "-DHOLD_TAP_SOURCE=\"${upstream}\""
    seed=1
    while [ "${seed}" -le "${seeds}" ]; do
        ours=$(HOLD_TAP_FUZZ_SEED="${seed}" HOLD_TAP_FUZZ_QUICK=0 HOLD_TAP_FUZZ_PRINT=1 \
            "${build_dir}/test_hold_tap" fuzz)
        theirs=$(HOLD_TAP_FUZZ_SEED="${seed}" HOLD_TAP_FUZZ_QUICK=0 HOLD_TAP_FUZZ_PRINT=1 \
            "${build_dir}/test_hold_tap_upstream" fuzz)
        if [ -z "${ours}" ] || [ "${ours}" != "${theirs}" ]; then
            echo "FAIL: seed ${seed} differs from upstream with quick tap disabled" >&2
            echo "  ours:     ${ours}" >&2
            echo "  upstream: ${theirs}" >&2
            exit 1
        fi
        seed=$((seed + 1))
    done
    echo "hold-tap differential: ${seeds} random sequences identical to upstream ZMK (quick tap disabled)"
else
    echo "hold-tap differential: SKIPPED (set ZMK_APP to compare with upstream ZMK)"
fi

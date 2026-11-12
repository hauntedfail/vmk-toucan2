#!/bin/sh
# SPDX-License-Identifier: MIT
# Execute the real two-finger double-tap input processor
# (src/input_processor_double_tap.c) on a mocked platform.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/double-tap-tests"
cc="${CC:-cc}"

# The force-included host_platform.h supplies the ABI; empty headers satisfy
# the production #include lines.
for header in \
    zephyr/device.h zephyr/kernel.h zephyr/logging/log.h zephyr/sys/atomic.h \
    zephyr/dt-bindings/input/input-event-codes.h drivers/input_processor.h \
    zmk/behavior.h zmk/keymap.h zmk/virtual_key_position.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done

# shellcheck disable=SC2086
"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 ${DOUBLE_TAP_CFLAGS:-} \
    -I"${build_dir}/stubs" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/double-tap/host_platform.h" \
    "${repo_dir}/tests/double-tap/test_double_tap.c" \
    -o "${build_dir}/test_double_tap"
"${build_dir}/test_double_tap"

#!/bin/sh
# SPDX-License-Identifier: MIT
# Execute the real central disconnect input guard (src/split_input_guard.c and
# src/split_input_guard_state.c) on a mocked platform.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/split-input-guard-tests"
cc="${CC:-cc}"

for header in \
    zephyr/kernel.h zephyr/spinlock.h zephyr/bluetooth/conn.h \
    zephyr/dt-bindings/input/input-event-codes.h zephyr/logging/log.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done

"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 \
    -I"${build_dir}/stubs" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/split-input-guard/host_platform.h" \
    "${repo_dir}/tests/split-input-guard/test_split_input_guard.c" \
    "${repo_dir}/src/split_input_guard_state.c" \
    -o "${build_dir}/test_split_input_guard"
"${build_dir}/test_split_input_guard"

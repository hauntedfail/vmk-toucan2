#!/bin/sh
# SPDX-License-Identifier: MIT
# Execute the real trackpad event queue (src/split_input_queue.c) and the real
# relay to the central half (src/split_input_relay.c) on a mocked platform.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/split-input-tests"
cc="${CC:-cc}"

# The force-included host_platform.h supplies the ABI; empty headers satisfy
# the production #include lines of the relay.
for header in \
    zephyr/kernel.h zephyr/init.h zephyr/logging/log.h zephyr/spinlock.h \
    zephyr/dt-bindings/input/input-event-codes.h zmk/split/transport/types.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done

flags="-std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 ${SPLIT_INPUT_CFLAGS:-}"

# 1. The queue: pure C, no platform at all.
# shellcheck disable=SC2086
"${cc}" ${flags} \
    -I"${repo_dir}/src" \
    "${repo_dir}/tests/split-input/test_split_input_queue.c" \
    "${repo_dir}/src/split_input_queue.c" \
    -o "${build_dir}/test_split_input_queue"
"${build_dir}/test_split_input_queue"

# 2. The relay, with the queue behind it.
# shellcheck disable=SC2086
"${cc}" ${flags} \
    -I"${build_dir}/stubs" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/split-input/host_platform.h" \
    "${repo_dir}/tests/split-input/test_split_input_relay.c" \
    "${repo_dir}/src/split_input_queue.c" \
    -o "${build_dir}/test_split_input_relay"
"${build_dir}/test_split_input_relay"

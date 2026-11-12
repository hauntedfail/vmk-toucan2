#!/bin/sh
# SPDX-License-Identifier: MIT
# Check the keys sent by the pinch zoom and browser navigation behaviors
# (src/cg_zoom.c, src/cg_nav.c) with the key macros of the pinned ZMK checkout.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/cg-keys-tests"
cc="${CC:-cc}"

# The key and modifier macros must be ZMK's own; a copy would hide exactly the
# kind of expansion mistake this test exists for.
bindings="${ZMK_APP:+${ZMK_APP}/include/dt-bindings/zmk}"
if [ -z "${bindings}" ] || [ ! -f "${bindings}/keys.h" ]; then
    echo "cg-keys: SKIPPED (set ZMK_APP to test against the ZMK key macros)"
    exit 0
fi

# Only dt-bindings/zmk is taken from ZMK. Everything else the sources include
# is an empty file; the force-included host_platform.h supplies the ABI.
for header in \
    zephyr/device.h zephyr/kernel.h zephyr/logging/log.h \
    drivers/behavior.h zmk/behavior.h zmk/event_manager.h \
    zmk/events/keycode_state_changed.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done
mkdir -p "${build_dir}/stubs/dt-bindings"
rm -rf "${build_dir}/stubs/dt-bindings/zmk"
cp -R "${bindings}" "${build_dir}/stubs/dt-bindings/zmk"

"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 \
    -I"${build_dir}/stubs" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/cg-keys/host_platform.h" \
    "${repo_dir}/tests/cg-keys/test_cg_keys.c" \
    -o "${build_dir}/test_cg_keys"
"${build_dir}/test_cg_keys"

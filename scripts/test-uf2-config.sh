#!/bin/sh
# SPDX-License-Identifier: MIT
# Host tests for the embedded VMK UF2 config block and every runtime consumer.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/uf2-config-tests"
cc="${CC:-cc}"

mkdir -p "${build_dir}"

# 1. Pure config layout, CRC-32, guard rejection, range validation, and accessors.
"${cc}" -std=gnu11 -Wall -Wextra -Werror -O2 \
    -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=1 \
    -DCONFIG_VMK_UF2_CONFIG=1 \
    -I"${repo_dir}/src" \
    "${repo_dir}/tests/uf2-config/test_uf2_config.c" \
    "${repo_dir}/src/vmk_uf2_config.c" \
    -o "${build_dir}/test_uf2_config"
"${build_dir}/test_uf2_config"

# 2. Watchdog consumer (src/vmk_watchdog.c).
for header in \
    zephyr/device.h zephyr/drivers/watchdog.h zephyr/init.h \
    zephyr/kernel.h zephyr/logging/log.h
do
    mkdir -p "${build_dir}/stubs_wdt/$(dirname -- "${header}")"
    : > "${build_dir}/stubs_wdt/${header}"
done
"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 \
    -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=1 \
    -DCONFIG_VMK_UF2_CONFIG=1 \
    -I"${build_dir}/stubs_wdt" \
    -I"${repo_dir}/src" \
    "${repo_dir}/tests/uf2-config/test_uf2_watchdog.c" \
    "${repo_dir}/src/vmk_uf2_config.c" \
    -o "${build_dir}/test_uf2_watchdog"
"${build_dir}/test_uf2_watchdog"

# 3. CG toggle, zoom, nav, swipe, and double-tap consumers.
bindings="${ZMK_APP:+${ZMK_APP}/include/dt-bindings/zmk}"
if [ -n "${bindings}" ] && [ -f "${bindings}/keys.h" ]; then
    for header in \
        zephyr/device.h zephyr/init.h zephyr/kernel.h zephyr/logging/log.h \
        zephyr/settings/settings.h zephyr/sys/atomic.h \
        zephyr/dt-bindings/input/input-event-codes.h \
        drivers/behavior.h drivers/input_processor.h \
        zmk/behavior.h zmk/endpoints.h zmk/event_manager.h \
        zmk/events/activity_state_changed.h zmk/events/keycode_state_changed.h \
        zmk/hid.h zmk/keymap.h zmk/virtual_key_position.h
    do
        mkdir -p "${build_dir}/stubs_cg/$(dirname -- "${header}")"
        : > "${build_dir}/stubs_cg/${header}"
    done
    mkdir -p "${build_dir}/stubs_cg/dt-bindings"
    rm -rf "${build_dir}/stubs_cg/dt-bindings/zmk"
    cp -R "${bindings}" "${build_dir}/stubs_cg/dt-bindings/zmk"

    "${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -O2 \
        -I"${build_dir}/stubs_cg" \
        -I"${repo_dir}/src" \
        -include "${repo_dir}/tests/uf2-config/host_platform_cg.h" \
        "${repo_dir}/tests/uf2-config/test_uf2_consumers_cg.c" \
        "${repo_dir}/src/vmk_uf2_config.c" \
        -o "${build_dir}/test_uf2_consumers_cg"
    "${build_dir}/test_uf2_consumers_cg"
else
    echo "uf2-config cg/gesture consumers: SKIPPED (set ZMK_APP to test with ZMK key macros)"
fi

# 4. Split disconnect guard (central) and split input relay (peripheral) consumers.
for header in \
    zephyr/kernel.h zephyr/init.h zephyr/spinlock.h zephyr/bluetooth/conn.h \
    zephyr/dt-bindings/input/input-event-codes.h zephyr/logging/log.h \
    zmk/split/transport/types.h
do
    mkdir -p "${build_dir}/stubs_split/$(dirname -- "${header}")"
    : > "${build_dir}/stubs_split/${header}"
done

"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 \
    -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=1 \
    -DCONFIG_VMK_UF2_CONFIG=1 \
    -I"${build_dir}/stubs_split" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/split-input-guard/host_platform.h" \
    "${repo_dir}/tests/uf2-config/test_uf2_consumers_split.c" \
    "${repo_dir}/src/split_input_guard_state.c" \
    "${repo_dir}/src/vmk_uf2_config.c" \
    -o "${build_dir}/test_uf2_consumers_guard"
"${build_dir}/test_uf2_consumers_guard"

"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -O2 \
    -DTEST_PERIPHERAL=1 \
    -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=0 \
    -DCONFIG_VMK_UF2_CONFIG=1 \
    -I"${build_dir}/stubs_split" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/split-input/host_platform.h" \
    "${repo_dir}/tests/uf2-config/test_uf2_consumers_split.c" \
    "${repo_dir}/src/split_input_queue.c" \
    "${repo_dir}/src/vmk_uf2_config.c" \
    -o "${build_dir}/test_uf2_consumers_relay"
"${build_dir}/test_uf2_consumers_relay"

# 5. Hold-tap consumer (src/behavior_hold_tap_qmk.c).
for header in \
    zephyr/device.h zephyr/kernel.h zephyr/logging/log.h \
    drivers/behavior.h dt-bindings/zmk/keys.h \
    zmk/keys.h zmk/behavior.h zmk/matrix.h zmk/endpoints.h \
    zmk/event_manager.h zmk/events/position_state_changed.h \
    zmk/events/keycode_state_changed.h
do
    mkdir -p "${build_dir}/stubs_ht/$(dirname -- "${header}")"
    : > "${build_dir}/stubs_ht/${header}"
done
"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -O2 \
    -DCONFIG_ZMK_SPLIT=1 -DCONFIG_ZMK_SPLIT_ROLE_CENTRAL=1 \
    -DCONFIG_VMK_UF2_CONFIG=1 \
    -I"${build_dir}/stubs_ht" \
    -I"${repo_dir}/src" \
    "${repo_dir}/tests/uf2-config/test_uf2_hold_tap.c" \
    "${repo_dir}/src/vmk_uf2_config.c" \
    -o "${build_dir}/test_uf2_hold_tap"
"${build_dir}/test_uf2_hold_tap"

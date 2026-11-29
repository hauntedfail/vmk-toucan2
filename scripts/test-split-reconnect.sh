#!/bin/sh
# SPDX-License-Identifier: MIT
# Execute the real split BLE central and peripheral reconnect logic
# (src/split_bt_central_vmk.c and src/split_bt_peripheral_vmk.c) on mocked stubs.
set -eu

repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
build_dir="${repo_dir}/build/split-reconnect-tests"
cc="${CC:-cc}"

for header in \
    zephyr/types.h zephyr/device.h zephyr/init.h zephyr/kernel.h \
    zephyr/bluetooth/bluetooth.h zephyr/bluetooth/conn.h zephyr/bluetooth/uuid.h \
    zephyr/bluetooth/gatt.h zephyr/bluetooth/hci.h zephyr/bluetooth/hci_types.h \
    zephyr/settings/settings.h zephyr/sys/byteorder.h zephyr/logging/log.h \
    zmk/stdlib.h zmk/ble.h zmk/behavior.h zmk/sensors.h \
    zmk/split/transport/central.h zmk/split/bluetooth/uuid.h zmk/split/bluetooth/service.h \
    zmk/event_manager.h zmk/events/position_state_changed.h zmk/events/sensor_event.h \
    zmk/events/battery_state_changed.h zmk/events/split_peripheral_status_changed.h \
    zmk/pointing/input_split.h zmk/hid_indicators_types.h zmk/physical_layouts.h \
    peripheral.h service.h
do
    mkdir -p "${build_dir}/stubs/$(dirname -- "${header}")"
    : > "${build_dir}/stubs/${header}"
done

"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -O2 \
    -I"${build_dir}/stubs" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/split-reconnect/host_platform.h" \
    "${repo_dir}/tests/split-reconnect/test_split_bt_central.c" \
    -o "${build_dir}/test_split_bt_central"
"${build_dir}/test_split_bt_central"

"${cc}" -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-function -O2 \
    -I"${build_dir}/stubs" \
    -I"${repo_dir}/src" \
    -include "${repo_dir}/tests/split-reconnect/host_platform.h" \
    "${repo_dir}/tests/split-reconnect/test_split_bt_peripheral.c" \
    -o "${build_dir}/test_split_bt_peripheral"
"${build_dir}/test_split_bt_peripheral"

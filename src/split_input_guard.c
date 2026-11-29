/* SPDX-License-Identifier: MIT */

/*
 * Central half: synthesize releases for any held peripheral input keys or
 * buttons when a split peripheral disconnects.
 *
 * In ZMK v0.3.0, split_central_disconnected() clears the peripheral's GATT
 * input subscriptions via release_peripheral_input_subs() without emitting
 * key-up events. If the right half sleeps, reboots, or loses radio while a
 * finger is touching the trackpad (INPUT_BTN_TOUCH -> Layer 4) or holding a
 * drag button, that layer or button remains stuck on the central half.
 *
 * This module wraps zmk_input_split_report_peripheral_event() via linker
 * --wrap to track held INPUT_EV_KEY states and registers a BLE connection
 * callback that schedules release synthesis whenever a split peripheral
 * (GAP role BT_CONN_ROLE_CENTRAL) disconnects.
 */

#include <zephyr/kernel.h>
#include <zephyr/spinlock.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <zephyr/logging/log.h>

#include "split_input_guard_state.h"
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

BUILD_ASSERT(SPLIT_INPUT_GUARD_TYPE_KEY == INPUT_EV_KEY,
             "split input guard tracks INPUT_EV_KEY events");

int __real_zmk_input_split_report_peripheral_event(uint8_t reg, uint8_t type, uint16_t code,
                                                   int32_t value, bool sync);

static struct split_input_guard_state guard_state;
static struct k_spinlock guard_lock;

static void guard_release_work_cb(struct k_work *work) {
    ARG_UNUSED(work);

    struct split_input_held_key held[SPLIT_INPUT_GUARD_MAX_HELD];
    const k_spinlock_key_t key = k_spin_lock(&guard_lock);
    const size_t count = split_input_guard_drain_all(&guard_state, held, ARRAY_SIZE(held));
    k_spin_unlock(&guard_lock, key);

    if (count == 0) {
        return;
    }

    LOG_WRN("Split peripheral disconnected with %zu held input key(s); synthesizing release",
            count);
    for (size_t i = 0; i < count; i++) {
        (void)__real_zmk_input_split_report_peripheral_event(held[i].reg, INPUT_EV_KEY,
                                                             held[i].code, 0, true);
    }
}

static K_WORK_DEFINE(guard_release_work, guard_release_work_cb);

int __wrap_zmk_input_split_report_peripheral_event(uint8_t reg, uint8_t type, uint16_t code,
                                                   int32_t value, bool sync) {
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!vmk_uf2_config_disconnect_guard_enabled()) {
        return __real_zmk_input_split_report_peripheral_event(reg, type, code, value, sync);
    }
#endif
    if (type == INPUT_EV_KEY) {
        const k_spinlock_key_t key = k_spin_lock(&guard_lock);
        split_input_guard_record(&guard_state, reg, type, code, value);
        k_spin_unlock(&guard_lock, key);
    }

    return __real_zmk_input_split_report_peripheral_event(reg, type, code, value, sync);
}

static void guard_bt_disconnected(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);

#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!vmk_uf2_config_disconnect_guard_enabled()) {
        return;
    }
#endif

    struct bt_conn_info info;
    if (bt_conn_get_info(conn, &info) != 0) {
        return;
    }

    /* Split central connects to peripheral halves as GAP Central; host links
     * are GAP Peripheral and must not release peripheral input state. */
    if (info.role != BT_CONN_ROLE_CENTRAL) {
        return;
    }

    (void)k_work_submit(&guard_release_work);
}

BT_CONN_CB_DEFINE(vmk_split_input_guard_cb) = {
    .disconnected = guard_bt_disconnected,
};

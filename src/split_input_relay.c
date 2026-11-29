/* SPDX-License-Identifier: MIT */

/*
 * Peripheral half: send trackpad events to the central half from a thread of
 * their own.
 *
 * ZMK v0.3.0 reports each input event to the split transport from Zephyr's
 * input thread (app/src/pointing/input_split.c), and the Bluetooth transport
 * calls bt_gatt_notify() right there. That call waits, without a timeout, for
 * a free transmit slot when the link to the central half is slow. Meanwhile
 * the trackpad driver keeps putting events on Zephyr's input queue from the
 * system work queue, also without a timeout. Once that queue is full the
 * system work queue is blocked, and the system work queue is the only place
 * where the Bluetooth host frees transmit slots (see conn_tx_alloc() and
 * tx_meta_data_alloc() in Zephyr). Nothing can make progress any more: the
 * trackpad and the keys of this half stay dead until it is power-cycled, and
 * the central half never learns that the fingers were lifted, so the layer
 * that is active while the trackpad is touched stays on.
 *
 * This file wraps zmk_split_peripheral_report_event() (linker --wrap, see
 * CMakeLists.txt). Input events are put on a queue that never blocks and are
 * sent by a dedicated work queue thread; that thread may wait for the radio
 * as long as it takes without holding up anything else. Key positions,
 * sensors and battery levels are passed through untouched: ZMK already sends
 * those from a thread of their own, and they call the function from inside
 * its own source file, which --wrap does not redirect anyway.
 *
 * Later ZMK versions queue input events in the transport itself. Remove this
 * file when the ZMK pin moves to one of them.
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/spinlock.h>
#include <zephyr/logging/log.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>

#include <zmk/split/transport/types.h>

#include "split_input_queue.h"
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

BUILD_ASSERT(SPLIT_INPUT_TYPE_REL == INPUT_EV_REL,
             "the queue merges exactly the relative input events");

int __real_zmk_split_peripheral_report_event(
    const struct zmk_split_transport_peripheral_event *event);

static struct split_input_event relay_slots[CONFIG_TOUCAN_SPLIT_INPUT_RELAY_QUEUE_SIZE];
static struct split_input_queue relay_queue =
    SPLIT_INPUT_QUEUE_INITIALIZER(relay_slots, ARRAY_SIZE(relay_slots));
static struct k_spinlock relay_lock;
/* A full queue is logged once per stall, not once per lost event. Guarded by
 * relay_lock. */
static bool relay_loss_logged;

K_THREAD_STACK_DEFINE(relay_stack, CONFIG_TOUCAN_SPLIT_INPUT_RELAY_STACK_SIZE);
static struct k_work_q relay_work_q;

static bool relay_take(struct split_input_event *item) {
    const k_spinlock_key_t key = k_spin_lock(&relay_lock);
    const bool taken = split_input_queue_pop(&relay_queue, item);

    if (!taken) {
        relay_loss_logged = false;
    }
    k_spin_unlock(&relay_lock, key);
    return taken;
}

/* Runs on the relay's own thread; the only place that may wait for the radio. */
static void relay_send_work_cb(struct k_work *work) {
    struct split_input_event item;

    while (relay_take(&item)) {
        const struct zmk_split_transport_peripheral_event event = {
            .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT,
            .data = {.input_event = {
                         .reg = item.reg,
                         .sync = item.sync,
                         .type = item.type,
                         .code = item.code,
                         .value = item.value,
                     }}};
        const int err = __real_zmk_split_peripheral_report_event(&event);

        if (err < 0) {
            /* Usually "not connected": the event is gone, as it always was. */
            LOG_DBG("Input event not sent to the central half (%d)", err);
        }
    }
}

static K_WORK_DEFINE(relay_send_work, relay_send_work_cb);

int __wrap_zmk_split_peripheral_report_event(
    const struct zmk_split_transport_peripheral_event *event) {
    if (event->type != ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT) {
        return __real_zmk_split_peripheral_report_event(event);
    }

    const struct split_input_event item = {
        .reg = event->data.input_event.reg,
        .sync = event->data.input_event.sync,
        .type = event->data.input_event.type,
        .code = event->data.input_event.code,
        .value = event->data.input_event.value,
    };

    const k_spinlock_key_t key = k_spin_lock(&relay_lock);
    const enum split_input_push_result result = split_input_queue_push(&relay_queue, &item);
    const bool lost =
        result == SPLIT_INPUT_PUSH_DROPPED || result == SPLIT_INPUT_PUSH_EVICTED;
    const bool log_loss = lost && !relay_loss_logged;

    if (log_loss) {
        relay_loss_logged = true;
    }
    k_spin_unlock(&relay_lock, key);

    if (result == SPLIT_INPUT_PUSH_FILTERED) {
        return 0;
    }

    if (log_loss) {
        LOG_WRN("Input event queue full, events are being lost (type %d code %d)", item.type,
                item.code);
    }

    const int err = k_work_submit_to_queue(&relay_work_q, &relay_send_work);

    if (err < 0) {
        /* The event stays queued and goes out with the next one. */
        LOG_ERR("Input event relay not running (%d)", err);
        return err;
    }
    return 0;
}

static int relay_init(void) {
    static const struct k_work_queue_config queue_config = {.name = "Split Input Relay"};

#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    split_input_queue_set_drop_zero_rel(&relay_queue, vmk_uf2_config_relay_drop_zero_rel());
#elif IS_ENABLED(CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL)
    split_input_queue_set_drop_zero_rel(&relay_queue, true);
#endif
    k_work_queue_start(&relay_work_q, relay_stack, K_THREAD_STACK_SIZEOF(relay_stack),
                       CONFIG_ZMK_SPLIT_BLE_PERIPHERAL_PRIORITY, &queue_config);
    return 0;
}

/* Before any driver can report an input event (they start at POST_KERNEL too,
 * but Zephyr's input thread only runs once initialisation is complete). */
SYS_INIT(relay_init, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);

/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * Input processor: a tap, or two taps in quick succession.
 *
 * The Toucan2 trackpad reports a two-finger tap as a press and a release of
 * one input button (the right mouse button). This processor holds such a tap
 * back for a short window. A second tap inside the window invokes the
 * "double" binding (smart zoom); a tap that stays alone invokes the "single"
 * binding (the right click) when the window closes. It is what macOS does on
 * its own trackpads, including the short delay of the right click.
 *
 * With `require-cg-swap`, the processor is only active while the Ctrl/GUI
 * swap of the selected endpoint is on, which this keyboard uses as "the host
 * is a Mac". On any other endpoint the events pass through untouched, so the
 * right click is immediate there.
 *
 * It only sees what the listener's base processor chain sees. While a layer
 * with its own trackpad processors is active (the scroll layers), a
 * two-finger tap stays an immediate right click.
 *
 * Events arrive on the input thread and the window closes on the system work
 * queue, so the one piece of shared state is an atomic flag.
 */

#define DT_DRV_COMPAT zmk_input_processor_double_tap

#include <zephyr/dt-bindings/input/input-event-codes.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <drivers/input_processor.h>

#include <zmk/behavior.h>
#include <zmk/keymap.h>
#include <zmk/virtual_key_position.h>

#include "cg_toggle.h"
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if !IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

enum ip_double_tap_binding {
    IP_DOUBLE_TAP_SINGLE,
    IP_DOUBLE_TAP_DOUBLE,
    IP_DOUBLE_TAP_BINDINGS,
};

struct ip_double_tap_config {
    uint8_t index;
    uint16_t code;
    uint32_t window_ms;
    bool require_cg_swap;
    const struct zmk_behavior_binding *bindings;
};

struct ip_double_tap_data {
    const struct device *dev;
    struct k_work_delayable window;
    /* 1 while a first tap is held back and its window is open. */
    atomic_t waiting;
    /* Presses that were not passed on; their releases are not passed on either. */
    uint8_t swallowed_presses;
    uint8_t input_device_index;
};

static int ip_double_tap_invoke(const struct device *dev, enum ip_double_tap_binding which) {
    const struct ip_double_tap_config *cfg = dev->config;
    const struct ip_double_tap_data *data = dev->data;

    struct zmk_behavior_binding_event event = {
        .position =
            ZMK_VIRTUAL_KEY_POSITION_BEHAVIOR_INPUT_PROCESSOR(data->input_device_index, cfg->index),
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };

    int ret = zmk_behavior_invoke_binding(&cfg->bindings[which], event, true);
    if (ret < 0) {
        return ret;
    }
    ret = zmk_behavior_invoke_binding(&cfg->bindings[which], event, false);
    return ret < 0 ? ret : 0;
}

/* The window closed and no second tap came: the tap was a single one. */
static void ip_double_tap_window_closed(struct k_work *work) {
    struct k_work_delayable *delayable = k_work_delayable_from_work(work);
    struct ip_double_tap_data *data = CONTAINER_OF(delayable, struct ip_double_tap_data, window);

    if (!atomic_cas(&data->waiting, 1, 0)) {
        return;
    }

    int ret = ip_double_tap_invoke(data->dev, IP_DOUBLE_TAP_SINGLE);
    if (ret < 0) {
        LOG_ERR("Single-tap binding failed: %d", ret);
    }
}

static int ip_double_tap_handle_event(const struct device *dev, struct input_event *event,
                                      uint32_t param1, uint32_t param2,
                                      struct zmk_input_processor_state *state) {
    const struct ip_double_tap_config *cfg = dev->config;
    struct ip_double_tap_data *data = dev->data;

    if (event->type != INPUT_EV_KEY || event->code != cfg->code) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    if (event->value == 0) {
        /* A release follows its press: swallowed with it, or passed with it. */
        if (data->swallowed_presses == 0) {
            return ZMK_INPUT_PROC_CONTINUE;
        }
        data->swallowed_presses--;
        return ZMK_INPUT_PROC_STOP;
    }

#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!vmk_uf2_config_double_tap_enabled()) {
        data->swallowed_presses = 0;
        return ZMK_INPUT_PROC_CONTINUE;
    }
    const bool require_cg_swap = vmk_uf2_config_double_tap_require_cg();
    const uint32_t window_ms = vmk_uf2_config_double_tap_window_ms();
#else
    const bool require_cg_swap = cfg->require_cg_swap;
    const uint32_t window_ms = cfg->window_ms;
#endif

    if (require_cg_swap && !cg_toggle_is_enabled()) {
        /*
         * Passed on, so its release is passed on as well. A release still
         * owed from an earlier swallowed press never came through here (it
         * may have gone through another processor chain): forget it, or it
         * would be taken from this press and leave the button down.
         */
        data->swallowed_presses = 0;
        return ZMK_INPUT_PROC_CONTINUE;
    }

    data->input_device_index = state->input_device_index;
    data->swallowed_presses++;

    if (atomic_cas(&data->waiting, 1, 0)) {
        /* Second tap inside the window. */
        k_work_cancel_delayable(&data->window);
        int ret = ip_double_tap_invoke(dev, IP_DOUBLE_TAP_DOUBLE);
        return ret < 0 ? ret : ZMK_INPUT_PROC_STOP;
    }

    /* First tap: hold it back until the window closes. */
    atomic_cas(&data->waiting, 0, 1);
    k_work_reschedule(&data->window, K_MSEC(window_ms));
    return ZMK_INPUT_PROC_STOP;
}

static struct zmk_input_processor_driver_api ip_double_tap_driver_api = {
    .handle_event = ip_double_tap_handle_event,
};

static int ip_double_tap_init(const struct device *dev) {
    struct ip_double_tap_data *data = dev->data;

    data->dev = dev;
    k_work_init_delayable(&data->window, ip_double_tap_window_closed);
    return 0;
}

#define IP_DOUBLE_TAP_INST(n)                                                                      \
    BUILD_ASSERT(DT_INST_PROP_LEN(n, bindings) == IP_DOUBLE_TAP_BINDINGS,                          \
                 "bindings must be <single tap>, <double tap>");                                   \
    static const struct zmk_behavior_binding ip_double_tap_bindings_##n[] = {                      \
        LISTIFY(DT_INST_PROP_LEN(n, bindings), ZMK_KEYMAP_EXTRACT_BINDING, (, ), DT_DRV_INST(n))}; \
    static const struct ip_double_tap_config ip_double_tap_config_##n = {                          \
        /* Virtual key positions after those of zmk,input-processor-behaviors. */                 \
        .index = DT_NUM_INST_STATUS_OKAY(zmk_input_processor_behaviors) + n,                       \
        .code = DT_INST_PROP(n, code),                                                             \
        .window_ms = DT_INST_PROP(n, window_ms),                                                   \
        .require_cg_swap = DT_INST_PROP(n, require_cg_swap),                                       \
        .bindings = ip_double_tap_bindings_##n,                                                    \
    };                                                                                             \
    static struct ip_double_tap_data ip_double_tap_data_##n;                                       \
    DEVICE_DT_INST_DEFINE(n, &ip_double_tap_init, NULL, &ip_double_tap_data_##n,                   \
                          &ip_double_tap_config_##n, POST_KERNEL,                                  \
                          CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &ip_double_tap_driver_api);

DT_INST_FOREACH_STATUS_OKAY(IP_DOUBLE_TAP_INST)

#endif /* central half */

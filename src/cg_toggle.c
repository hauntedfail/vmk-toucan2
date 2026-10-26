/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * "Toggle Ctrl GUI" behavior and persistent state for the beekeeb Toucan2.
 *
 * The toggle behavior itself does not touch HID state: it only flips a flag
 * and asks the endpoint layer to send a fresh keyboard report. The actual
 * Ctrl/GUI exchange is applied in cg_toggle_report.c, where the final HID
 * keyboard report is built. Keeping the two concerns apart means that:
 *
 *   - the logical modifier state tracked by ZMK never changes when the swap
 *     state changes, so press/release pairing can never be broken,
 *   - every behavior that produces modifiers through any code path is
 *     covered, because the exchange happens at the very last stage,
 *   - toggling while modifiers are held merely re-reports the current state.
 */

#define DT_DRV_COMPAT zmk_behavior_cg_toggle

#include <zephyr/device.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <string.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>

#include <dt-bindings/zmk/hid_usage_pages.h>

#include "cg_toggle.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Keyboard reports are only generated on the central half of a split. */
#define CG_TOGGLE_CENTRAL_HID                                                                \
    (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

struct cg_toggle_config {
    enum cg_toggle_mode mode;
};

static bool cg_toggle_state;

#if IS_ENABLED(CONFIG_SETTINGS)
static struct k_work_delayable cg_toggle_save_work;

static void cg_toggle_save_now(void) {
    int rc = settings_save_one("cg_toggle/enabled", &cg_toggle_state, sizeof(cg_toggle_state));
    if (rc < 0) {
        LOG_ERR("Failed to save Ctrl/GUI swap state: %d", rc);
    }
}

static void cg_toggle_save_work_handler(struct k_work *work) { cg_toggle_save_now(); }

static void cg_toggle_schedule_save(void) {
    /*
     * Coalesce rapid toggles into one flash write. ZMK's global
     * CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE is 60 s by default, which is too long
     * for a rare explicit action such as this one: a quick power-off would
     * lose the change. A local, shorter debounce is used instead (configurable
     * through CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS).
     */
    k_work_reschedule(&cg_toggle_save_work, K_MSEC(CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS));
}

static int cg_toggle_settings_load_cb(const char *name, size_t len, settings_read_cb read_cb,
                                      void *cb_arg) {
    const char *next;

    if (!settings_name_steq(name, "enabled", &next) || next) {
        return -ENOENT;
    }

    if (len != sizeof(cg_toggle_state)) {
        return -EINVAL;
    }

    bool loaded = false;
    int rc = read_cb(cb_arg, &loaded, sizeof(loaded));
    if (rc < 0) {
        return rc;
    }

    cg_toggle_state = loaded;
    LOG_DBG("Restored Ctrl/GUI swap state: %d", cg_toggle_state);
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(cg_toggle, "cg_toggle", NULL, cg_toggle_settings_load_cb, NULL,
                               NULL);

/*
 * Deep sleep on nRF52 boards is a system-off power state: the state change
 * must already be in flash before the CPU stops, so flush a pending save
 * synchronously instead of waiting for the timer.
 */
static int cg_toggle_activity_listener(const zmk_event_t *eh) {
    const struct zmk_activity_state_changed *ev = as_zmk_activity_state_changed(eh);
    if (ev != NULL && ev->state == ZMK_ACTIVITY_SLEEP &&
        k_work_delayable_is_pending(&cg_toggle_save_work)) {
        k_work_cancel_delayable(&cg_toggle_save_work);
        cg_toggle_save_now();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(cg_toggle, cg_toggle_activity_listener);
ZMK_SUBSCRIPTION(cg_toggle, zmk_activity_state_changed);

static int cg_toggle_settings_init(void) {
    k_work_init_delayable(&cg_toggle_save_work, cg_toggle_save_work_handler);
    return 0;
}

SYS_INIT(cg_toggle_settings_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
#else

static void cg_toggle_schedule_save(void) {}

#endif /* IS_ENABLED(CONFIG_SETTINGS) */

bool cg_toggle_is_enabled(void) { return cg_toggle_state; }

void cg_toggle_set_enabled(bool enabled) {
    if (cg_toggle_state == enabled) {
        return;
    }

    cg_toggle_state = enabled;
    LOG_DBG("Ctrl/GUI swap state -> %d", enabled);

#if CG_TOGGLE_CENTRAL_HID
    /*
     * Re-send the current keyboard report so a modifier that is held while
     * the state changes is re-reported with the new mapping. The internal
     * HID modifier bookkeeping is untouched; only the report that the host
     * receives changes.
     */
    int rc = zmk_endpoints_send_report(HID_USAGE_KEY);
    if (rc < 0) {
        LOG_DBG("Unable to send keyboard report after Ctrl/GUI swap change: %d", rc);
    }
#endif

    cg_toggle_schedule_save();
}

static enum cg_toggle_mode cg_toggle_parse_mode(const char *mode) {
    if (strcmp(mode, "on") == 0) {
        return CG_TOGGLE_MODE_ON;
    }
    if (strcmp(mode, "off") == 0) {
        return CG_TOGGLE_MODE_OFF;
    }
    return CG_TOGGLE_MODE_FLIP;
}

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int cg_toggle_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    const struct cg_toggle_config *config = dev->config;
    bool target = cg_toggle_target_state(config->mode, cg_toggle_state);

    /*
     * Only act on press. The release handler is intentionally a no-op, so
     * one physical press results in exactly one state change.
     */
    cg_toggle_set_enabled(target);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int cg_toggle_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api cg_toggle_driver_api = {
    .binding_pressed = cg_toggle_binding_pressed,
    .binding_released = cg_toggle_binding_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define CG_TOGGLE_INST(n)                                                                         \
    static struct cg_toggle_config cg_toggle_config_##n;                                          \
    static int cg_toggle_init_##n(const struct device *dev) {                                     \
        struct cg_toggle_config *config = (struct cg_toggle_config *)dev->config;                 \
        config->mode = cg_toggle_parse_mode(DT_INST_PROP_OR(n, toggle_mode, "flip"));             \
        return 0;                                                                                 \
    }                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, cg_toggle_init_##n, NULL, NULL, &cg_toggle_config_##n, POST_KERNEL, \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &cg_toggle_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CG_TOGGLE_INST)

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

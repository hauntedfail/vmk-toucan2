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
 *
 * On the half that talks to the hosts, the flag is kept per endpoint (USB and
 * each BLE profile). Selecting another BLE profile, or moving between USB and
 * BLE, therefore brings that host's own state with it: there is no second
 * step after switching devices. The toggle keys change the state of the
 * endpoint that is selected when they are pressed.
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
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Keyboard reports are only generated on the central half of a split. */
#define CG_TOGGLE_CENTRAL_HID                                                                \
    (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

struct cg_toggle_config {
    enum cg_toggle_mode mode;
};

/*
 * The single state of firmware before per-endpoint states ("cg_toggle/enabled"
 * in settings). The peripheral half still uses only this. On the central half
 * it is what every endpoint starts from until per-endpoint states exist.
 */
static bool cg_toggle_state;
static void (*cg_toggle_change_cb)(void);
static int cg_toggle_last_save_rc;

static void cg_toggle_notify_change(void) {
    if (cg_toggle_change_cb != NULL) {
        cg_toggle_change_cb();
    }
}

void cg_toggle_set_change_callback(void (*cb)(void)) { cg_toggle_change_cb = cb; }

int cg_toggle_last_save_error(void) { return cg_toggle_last_save_rc; }

#if CG_TOGGLE_CENTRAL_HID

BUILD_ASSERT(ZMK_ENDPOINT_COUNT <= CG_TOGGLE_MAX_ENDPOINTS,
             "Ctrl/GUI swap states are kept in a 32 bit field");

/* Bit n = state of endpoint index n ("cg_toggle/endpoints" in settings). */
static uint32_t cg_toggle_endpoint_states;

/* False until the states were restored from settings or changed by a key. */
static bool cg_toggle_endpoint_states_known;

static uint32_t cg_toggle_current_states(void) {
    if (cg_toggle_endpoint_states_known) {
        return cg_toggle_endpoint_states;
    }
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!cg_toggle_state) {
        return ((uint32_t)vmk_uf2_config_cg_default_endpoints()) &
               cg_toggle_endpoint_mask(ZMK_ENDPOINT_COUNT);
    }
#endif
    return cg_toggle_endpoint_initial(cg_toggle_state, ZMK_ENDPOINT_COUNT);
}

/*
 * Asked every time instead of being cached from zmk_endpoint_changed, so the
 * state cannot lag behind the endpoint. ZMK empties the report on the old
 * endpoint before it selects the new one, and nothing is held afterwards, so
 * no modifier crosses a switch with the other host's mapping. A report built
 * on another thread at the very instant of a switch may see the endpoint half
 * updated; the index is still one of this build's endpoints.
 */
static int cg_toggle_current_endpoint(void) {
    return zmk_endpoint_instance_to_index(zmk_endpoints_selected());
}

#endif /* CG_TOGGLE_CENTRAL_HID */

#if IS_ENABLED(CONFIG_SETTINGS)
static struct k_work_delayable cg_toggle_save_work;

static void cg_toggle_save_now(void) {
#if CG_TOGGLE_CENTRAL_HID
    int rc = settings_save_one("cg_toggle/endpoints", &cg_toggle_endpoint_states,
                               sizeof(cg_toggle_endpoint_states));
#else
    int rc = settings_save_one("cg_toggle/enabled", &cg_toggle_state, sizeof(cg_toggle_state));
#endif
    int prev_rc = cg_toggle_last_save_rc;
    cg_toggle_last_save_rc = rc < 0 ? rc : 0;
    if (rc < 0) {
        LOG_ERR("Failed to save Ctrl/GUI swap state: %d", rc);
    }
    if (cg_toggle_last_save_rc != prev_rc) {
        cg_toggle_notify_change();
    }
}

static void cg_toggle_save_work_handler(struct k_work *work) { cg_toggle_save_now(); }

static void cg_toggle_schedule_save(void) {
    /*
     * Coalesce rapid toggles into one flash write. ZMK's global
     * CONFIG_ZMK_SETTINGS_SAVE_DEBOUNCE is 60 s by default, which is too long
     * for a rare explicit action such as this one: a quick power-off would
     * lose the change. A local, shorter debounce is used instead (configurable
     * through CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS or the UF2 config block).
     */
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    const uint32_t delay_ms = vmk_uf2_config_cg_save_delay_ms();
#else
    const uint32_t delay_ms = CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS;
#endif
    k_work_reschedule(&cg_toggle_save_work, K_MSEC(delay_ms));
}

#if CG_TOGGLE_CENTRAL_HID
static int cg_toggle_load_endpoint_states(size_t len, settings_read_cb read_cb, void *cb_arg) {
    if (len != sizeof(cg_toggle_endpoint_states)) {
        return -EINVAL;
    }

    uint32_t loaded = 0;
    int rc = read_cb(cb_arg, &loaded, sizeof(loaded));
    if (rc < 0) {
        return rc;
    }

    cg_toggle_endpoint_states = loaded & cg_toggle_endpoint_mask(ZMK_ENDPOINT_COUNT);
    cg_toggle_endpoint_states_known = true;
    LOG_DBG("Restored Ctrl/GUI swap states: 0x%02x", (unsigned int)cg_toggle_endpoint_states);
    cg_toggle_notify_change();
    return 0;
}
#endif /* CG_TOGGLE_CENTRAL_HID */

static int cg_toggle_settings_load_cb(const char *name, size_t len, settings_read_cb read_cb,
                                      void *cb_arg) {
    const char *next;

#if CG_TOGGLE_CENTRAL_HID
    /* Wins over "enabled" whichever of the two is read first. */
    if (settings_name_steq(name, "endpoints", &next) && !next) {
        return cg_toggle_load_endpoint_states(len, read_cb, cb_arg);
    }
#endif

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
    cg_toggle_notify_change();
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

#if CG_TOGGLE_CENTRAL_HID

bool cg_toggle_is_enabled(void) {
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!vmk_uf2_config_cg_toggle_enabled()) {
        return false;
    }
#endif
    return cg_toggle_endpoint_get(cg_toggle_current_states(), cg_toggle_current_endpoint(),
                                  ZMK_ENDPOINT_COUNT);
}

void cg_toggle_set_enabled(bool enabled) {
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!vmk_uf2_config_cg_toggle_enabled()) {
        return;
    }
#endif
    int endpoint = cg_toggle_current_endpoint();
    if (!cg_toggle_endpoint_valid(endpoint, ZMK_ENDPOINT_COUNT)) {
        LOG_ERR("No Ctrl/GUI swap state for endpoint %d", endpoint);
        return;
    }

    uint32_t states = cg_toggle_current_states();
    if (cg_toggle_endpoint_get(states, endpoint, ZMK_ENDPOINT_COUNT) == enabled) {
        return;
    }

    cg_toggle_endpoint_states =
        cg_toggle_endpoint_with(states, endpoint, ZMK_ENDPOINT_COUNT, enabled);
    cg_toggle_endpoint_states_known = true;
    LOG_DBG("Ctrl/GUI swap state of endpoint %d -> %d", endpoint, enabled);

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

    cg_toggle_schedule_save();
    cg_toggle_notify_change();
}

#else

bool cg_toggle_is_enabled(void) { return cg_toggle_state; }

void cg_toggle_set_enabled(bool enabled) {
    if (cg_toggle_state == enabled) {
        return;
    }

    cg_toggle_state = enabled;
    LOG_DBG("Ctrl/GUI swap state -> %d", enabled);

    cg_toggle_schedule_save();
    cg_toggle_notify_change();
}

#endif /* CG_TOGGLE_CENTRAL_HID */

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
    bool target = cg_toggle_target_state(config->mode, cg_toggle_is_enabled());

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

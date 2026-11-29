/*
 * Copyright (c) 2026 VMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * Dynamic OS-aware 3-finger swipe behaviors for VMK Toucan 2.
 *
 * Replaces the compile-time TOUCAN_WIN_MODE switch in swipe_button_mapper so
 * switching between a macOS endpoint (Ctrl/GUI swap on) and a Windows endpoint
 * (Ctrl/GUI swap off) immediately adapts 3-finger swipe shortcuts without
 * reflashing firmware:
 *
 *   - macOS mode (swap on):  LC(LG(UP / RIGHT / DOWN / LEFT))
 *     (LCTL | LGUI is symmetric under the Ctrl/GUI report exchange)
 *   - Windows mode (swap off): LG(TAB), LG(RIGHT), LG(D), LG(LEFT)
 */

#define DT_DRV_COMPAT zmk_behavior_cg_swipe

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <string.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>

#include <dt-bindings/zmk/keys.h>
#include <dt-bindings/zmk/modifiers.h>

#include "cg_toggle.h"
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if !IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

enum cg_swipe_direction {
    CG_SWIPE_UP,
    CG_SWIPE_RIGHT,
    CG_SWIPE_DOWN,
    CG_SWIPE_LEFT,
};

struct cg_swipe_config {
    enum cg_swipe_direction direction;
};

static uint32_t cg_swipe_encoded_keycode(enum cg_swipe_direction direction) {
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    bool mac_mode = vmk_uf2_config_resolve_mac_mode(cg_toggle_is_enabled());
#else
    bool mac_mode = cg_toggle_is_enabled();
#endif

    switch (direction) {
    case CG_SWIPE_UP:
        return mac_mode ? LC(LG(UP)) : LG(TAB);
    case CG_SWIPE_RIGHT:
        return mac_mode ? LC(LG(RIGHT)) : LG(RIGHT);
    case CG_SWIPE_DOWN:
        return mac_mode ? LC(LG(DOWN)) : LG(D);
    case CG_SWIPE_LEFT:
    default:
        return mac_mode ? LC(LG(LEFT)) : LG(LEFT);
    }
}

static int cg_swipe_binding_pressed(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    const struct cg_swipe_config *config = dev->config;
    uint32_t encoded = cg_swipe_encoded_keycode(config->direction);

    int err = raise_zmk_keycode_state_changed_from_encoded(encoded, true, event.timestamp);
    if (err < 0) {
        return err;
    }
    return raise_zmk_keycode_state_changed_from_encoded(encoded, false, event.timestamp);
}

static int cg_swipe_binding_released(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api cg_swipe_driver_api = {
    .binding_pressed = cg_swipe_binding_pressed,
    .binding_released = cg_swipe_binding_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define CG_SWIPE_DIRECTION_FROM_STR(str)                                                           \
    (strcmp(str, "up") == 0      ? CG_SWIPE_UP                                                     \
     : strcmp(str, "right") == 0 ? CG_SWIPE_RIGHT                                                  \
     : strcmp(str, "down") == 0  ? CG_SWIPE_DOWN                                                   \
                                 : CG_SWIPE_LEFT)

#define CG_SWIPE_INST(n)                                                                           \
    static struct cg_swipe_config cg_swipe_config_##n;                                             \
    static int cg_swipe_init_##n(const struct device *dev) {                                       \
        struct cg_swipe_config *config = (struct cg_swipe_config *)dev->config;                    \
        config->direction = CG_SWIPE_DIRECTION_FROM_STR(DT_INST_PROP_OR(n, direction, "up"));      \
        return 0;                                                                                  \
    }                                                                                              \
    BEHAVIOR_DT_INST_DEFINE(n, cg_swipe_init_##n, NULL, NULL, &cg_swipe_config_##n, POST_KERNEL,   \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &cg_swipe_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CG_SWIPE_INST)

#endif /* central half */

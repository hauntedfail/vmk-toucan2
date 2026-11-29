/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * OS-aware browser back/forward behaviors for the Toucan2.
 *
 * These send the browser navigation shortcut of the current Ctrl/GUI mode:
 *
 *   - macOS mode (swap on): Command+[ / Command+]  (emitted as Ctrl+[ / Ctrl+]
 *     and turned into Command by the report-level Ctrl/GUI exchange)
 *   - Windows mode (swap off): Alt+Left / Alt+Right
 *
 * Everything happens in the firmware; no companion app is involved and the
 * host only sees the Toucan2 HID device.
 */

#define DT_DRV_COMPAT zmk_behavior_cg_nav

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

enum cg_nav_direction {
    CG_NAV_BACK,
    CG_NAV_FORWARD,
};

struct cg_nav_config {
    enum cg_nav_direction direction;
};

static uint32_t cg_nav_encoded_keycode(enum cg_nav_direction direction) {
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    bool mac_mode = vmk_uf2_config_resolve_mac_mode(cg_toggle_is_enabled());
#else
    bool mac_mode = cg_toggle_is_enabled();
#endif

    if (direction == CG_NAV_BACK) {
        return mac_mode ? APPLY_MODS(MOD_LCTL, LEFT_BRACKET) : APPLY_MODS(MOD_LALT, LEFT);
    }

    return mac_mode ? APPLY_MODS(MOD_LCTL, RIGHT_BRACKET) : APPLY_MODS(MOD_LALT, RIGHT);
}

static int cg_nav_binding_pressed(struct zmk_behavior_binding *binding,
                                  struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    const struct cg_nav_config *config = dev->config;
    uint32_t encoded = cg_nav_encoded_keycode(config->direction);

    int err = raise_zmk_keycode_state_changed_from_encoded(encoded, true, event.timestamp);
    if (err < 0) {
        return err;
    }
    return raise_zmk_keycode_state_changed_from_encoded(encoded, false, event.timestamp);
}

static int cg_nav_binding_released(struct zmk_behavior_binding *binding,
                                   struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api cg_nav_driver_api = {
    .binding_pressed = cg_nav_binding_pressed,
    .binding_released = cg_nav_binding_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define CG_NAV_DIRECTION_FROM_STR(str)                                                           \
    (strcmp(str, "back") == 0 ? CG_NAV_BACK : CG_NAV_FORWARD)

#define CG_NAV_INST(n)                                                                            \
    static struct cg_nav_config cg_nav_config_##n;                                                \
    static int cg_nav_init_##n(const struct device *dev) {                                        \
        struct cg_nav_config *config = (struct cg_nav_config *)dev->config;                       \
        config->direction = CG_NAV_DIRECTION_FROM_STR(DT_INST_PROP_OR(n, direction, "back"));     \
        return 0;                                                                                 \
    }                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, cg_nav_init_##n, NULL, NULL, &cg_nav_config_##n, POST_KERNEL,       \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &cg_nav_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CG_NAV_INST)

#endif /* central half */

/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * OS-aware zoom behaviors for the Toucan2 trackpad pinch gesture.
 *
 * The trackpad's pinch is turned into key presses by the zmk-input-zoom
 * input processor. ZMK cannot emit an Apple-style multitouch zoom gesture,
 * so the closest equivalent is the operating system's view-only zoom
 * shortcut:
 *
 *   - macOS:   Accessibility zoom (Option+Command+= / Option+Command+-)
 *   - Windows: Magnifier (Win+Numpad + / Win+Numpad -)
 *
 * Which one to send is derived from the existing Ctrl/GUI swap state:
 * swap ON is the "macOS mode" (physical Ctrl reports as GUI/Command) and
 * swap OFF is the Windows mode. Because the Ctrl/GUI exchange is applied to
 * the final HID report, the macOS chord is emitted as Ctrl+Alt+... and the
 * report wrapper turns the Ctrl bit into GUI (Command) before it reaches the
 * host.
 */

#define DT_DRV_COMPAT zmk_behavior_cg_zoom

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

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/*
 * Keycode events (and therefore this behavior) only exist on the half that
 * builds the HID report. The peripheral half has no use for the zoom
 * behaviors: the trackpad input processors run on the central half.
 */
#if !IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

enum cg_zoom_direction {
    CG_ZOOM_IN,
    CG_ZOOM_OUT,
};

struct cg_zoom_config {
    enum cg_zoom_direction direction;
};

static uint32_t cg_zoom_encoded_keycode(enum cg_zoom_direction direction) {
    bool mac_mode = cg_toggle_is_enabled();

    if (direction == CG_ZOOM_IN) {
        /*
         * macOS Accessibility zoom in is Option+Command+=. While the
         * Ctrl/GUI exchange is on, a Ctrl bit is reported as GUI, so emit
         * Ctrl+Alt+=.
         *
         * Windows Magnifier zoom in is Win+Numpad+.
         */
        return mac_mode ? APPLY_MODS(MOD_LCTL | MOD_LALT, EQUAL)
                        : APPLY_MODS(MOD_LGUI, KP_PLUS);
    }

    return mac_mode ? APPLY_MODS(MOD_LCTL | MOD_LALT, MINUS)
                    : APPLY_MODS(MOD_LGUI, KP_MINUS);
}

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int cg_zoom_binding_pressed(struct zmk_behavior_binding *binding,
                                   struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    const struct cg_zoom_config *config = dev->config;
    uint32_t encoded = cg_zoom_encoded_keycode(config->direction);

    int err = raise_zmk_keycode_state_changed_from_encoded(encoded, true, event.timestamp);
    if (err < 0) {
        return err;
    }
    return raise_zmk_keycode_state_changed_from_encoded(encoded, false, event.timestamp);
}

static int cg_zoom_binding_released(struct zmk_behavior_binding *binding,
                                    struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api cg_zoom_driver_api = {
    .binding_pressed = cg_zoom_binding_pressed,
    .binding_released = cg_zoom_binding_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define CG_ZOOM_DIRECTION_FROM_STR(str)                                                          \
    (strcmp(str, "in") == 0 ? CG_ZOOM_IN : CG_ZOOM_OUT)

#define CG_ZOOM_INST(n)                                                                           \
    static struct cg_zoom_config cg_zoom_config_##n;                                              \
    static int cg_zoom_init_##n(const struct device *dev) {                                       \
        struct cg_zoom_config *config = (struct cg_zoom_config *)dev->config;                     \
        config->direction = CG_ZOOM_DIRECTION_FROM_STR(DT_INST_PROP_OR(n, direction, "in"));      \
        return 0;                                                                                 \
    }                                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, cg_zoom_init_##n, NULL, NULL, &cg_zoom_config_##n, POST_KERNEL,     \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &cg_zoom_driver_api);

DT_INST_FOREACH_STATUS_OKAY(CG_ZOOM_INST)

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */

#endif /* central half */

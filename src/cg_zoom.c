/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * Zoom behaviors for the Toucan2 trackpad pinch gesture, with a fallback
 * for hosts that do not run a companion app.
 *
 * The trackpad's pinch is turned into key presses by the zmk-input-zoom
 * input processor. Each step emits:
 *
 *   1. an F20 press/release marker that a companion host app can intercept,
 *   2. the standard browser zoom chord: Command+= / Command+- on macOS,
 *      Ctrl+= / Ctrl+- on Windows.
 *
 * Without a companion app the marker is ignored (F20 has no standard
 * meaning) and the browser's normal zoom works. With the companion app the
 * marker tells it to upgrade the following chord to the app-specific action
 * and suppress the standard chord. Because the Ctrl/GUI exchange is applied
 * to the final HID report, the chord is emitted as Ctrl+=/- and becomes
 * Command+=/- while the Ctrl/GUI swap is on (macOS mode).
 *
 * The companion app design (including the macOS limitation: the Apple
 * "smart zoom" gesture cannot be synthesized through public APIs) is
 * documented in docs/HOST-APP.md.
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
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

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
    /* Not a direction: the smart zoom toggle, which is the marker alone. */
    CG_ZOOM_SMART,
};

struct cg_zoom_config {
    enum cg_zoom_direction direction;
};

/*
 * Standard zoom chord. The Ctrl/GUI exchange turns the Ctrl bit into GUI when
 * the macOS mode is active, so the same encoded chord produces Command+= on
 * macOS and Ctrl+= on Windows.
 */
static uint32_t cg_zoom_standard_keycode(enum cg_zoom_direction direction) {
    /*
     * ZMK's LC() pastes its argument into `MOD_LCTL << 24 | keycode` without
     * parentheses, so it must be given a single key, never an expression: a
     * conditional there is parsed as `(mods | condition) ? EQUAL : MINUS`,
     * which is always a bare EQUAL.
     */
    return direction == CG_ZOOM_IN ? LC(EQUAL) : LC(MINUS);
}

/* Marker intercepted by the companion app; harmless without it. */
static const uint32_t CG_ZOOM_MARKER = F20;

/*
 * Smart zoom has no keyboard shortcut to fall back on, so it is a marker of
 * its own with no chord after it. Without the companion app nothing happens.
 */
static const uint32_t CG_SMART_ZOOM_MARKER = F19;

static int cg_zoom_raise_tap(uint32_t encoded, int64_t timestamp) {
    int err = raise_zmk_keycode_state_changed_from_encoded(encoded, true, timestamp);
    if (err < 0) {
        return err;
    }
    return raise_zmk_keycode_state_changed_from_encoded(encoded, false, timestamp);
}

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int cg_zoom_binding_pressed(struct zmk_behavior_binding *binding,
                                   struct zmk_behavior_binding_event event) {
    const struct device *dev = zmk_behavior_get_binding(binding->behavior_dev);
    if (dev == NULL) {
        return -ENODEV;
    }

    const struct cg_zoom_config *config = dev->config;

    if (config->direction == CG_ZOOM_SMART) {
        return cg_zoom_raise_tap(CG_SMART_ZOOM_MARKER, event.timestamp);
    }

    /* Marker first: a running companion app suppresses the chord that follows
     * it and performs the app-specific action. */
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (vmk_uf2_config_zoom_marker_enabled())
#endif
    {
        int err = cg_zoom_raise_tap(CG_ZOOM_MARKER, event.timestamp);
        if (err < 0) {
            return err;
        }
    }

    return cg_zoom_raise_tap(cg_zoom_standard_keycode(config->direction), event.timestamp);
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
    (strcmp(str, "in") == 0 ? CG_ZOOM_IN                                                         \
                            : (strcmp(str, "smart") == 0 ? CG_ZOOM_SMART : CG_ZOOM_OUT))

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

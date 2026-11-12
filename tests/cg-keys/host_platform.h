/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Minimal host ABI for the real src/cg_zoom.c and src/cg_nav.c. It is
 * force-included by scripts/test-cg-keys.sh. The key and modifier macros are
 * NOT mocked: they come from the pinned ZMK checkout (dt-bindings/zmk), because
 * how those macros expand is part of what is under test.
 */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONFIG_ZMK_SPLIT 1
#define CONFIG_ZMK_SPLIT_ROLE_CENTRAL 1
#define CONFIG_ZMK_LOG_LEVEL 4
#define CONFIG_ZMK_BEHAVIOR_METADATA 0
#define IS_ENABLED(value) (value)

/* Fixtures instantiate the behavior devices in C; devicetree is not under test. */
#define DT_HAS_COMPAT_STATUS_OKAY(compat) 1
#define DT_INST_FOREACH_STATUS_OKAY(fn)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_ERR(...)

struct device {
    const void *config;
};
struct zmk_behavior_binding {
    const char *behavior_dev;
};
struct zmk_behavior_binding_event {
    uint32_t position;
    int64_t timestamp;
};
enum behavior_locality { BEHAVIOR_LOCALITY_CENTRAL };
struct behavior_driver_api {
    int (*binding_pressed)(struct zmk_behavior_binding *binding,
                           struct zmk_behavior_binding_event event);
    int (*binding_released)(struct zmk_behavior_binding *binding,
                            struct zmk_behavior_binding_event event);
    enum behavior_locality locality;
};
#define ZMK_BEHAVIOR_OPAQUE 0
const struct device *zmk_behavior_get_binding(const char *name);

/* Records the encoded keycode exactly as ZMK would receive it. */
int raise_zmk_keycode_state_changed_from_encoded(uint32_t encoded, bool pressed,
                                                 int64_t timestamp);

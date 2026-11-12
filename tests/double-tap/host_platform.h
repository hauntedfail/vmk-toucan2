/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Minimal host ABI for the real src/input_processor_double_tap.c. It is
 * force-included by scripts/test-double-tap.sh; the production #include lines
 * resolve to empty files. The double-tap logic itself is not re-implemented.
 */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONFIG_ZMK_SPLIT 1
#define CONFIG_ZMK_SPLIT_ROLE_CENTRAL 1
#define CONFIG_ZMK_LOG_LEVEL 4
#define IS_ENABLED(value) (value)
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define CONTAINER_OF(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))

/* Fixtures instantiate the device in C; devicetree is not under test. */
#define DT_INST_FOREACH_STATUS_OKAY(fn)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_ERR(...)

struct device {
    const void *config;
    void *data;
};

/* Input events, as the trackpad driver reports them. */
#define INPUT_EV_KEY 0x01
#define INPUT_EV_REL 0x02
#define INPUT_BTN_0 0x100
#define INPUT_BTN_1 0x101
struct input_event {
    uint8_t sync;
    uint8_t type;
    uint16_t code;
    int32_t value;
};

#define ZMK_INPUT_PROC_CONTINUE 0
#define ZMK_INPUT_PROC_STOP 1
struct zmk_input_processor_state {
    uint8_t input_device_index;
    int16_t *remainder;
};
struct zmk_input_processor_driver_api {
    int (*handle_event)(const struct device *dev, struct input_event *event, uint32_t param1,
                        uint32_t param2, struct zmk_input_processor_state *state);
};

/* Atomics: the tests are single-threaded, so plain variables do. */
typedef long atomic_t;
typedef long atomic_val_t;
static inline bool atomic_cas(atomic_t *target, atomic_val_t old_value, atomic_val_t new_value) {
    if (*target != old_value) {
        return false;
    }
    *target = new_value;
    return true;
}

/* Delayed work: the test decides when the timer fires. */
struct k_work {
    int unused;
};
struct k_work_delayable {
    struct k_work work;
    void (*handler)(struct k_work *work);
    bool pending;
    int64_t delay_ms;
};
typedef int64_t k_timeout_t;
#define K_MSEC(ms) ((k_timeout_t)(ms))
void k_work_init_delayable(struct k_work_delayable *work, void (*handler)(struct k_work *work));
int k_work_reschedule(struct k_work_delayable *work, k_timeout_t delay);
int k_work_cancel_delayable(struct k_work_delayable *work);
static inline struct k_work_delayable *k_work_delayable_from_work(struct k_work *work) {
    return CONTAINER_OF(work, struct k_work_delayable, work);
}
int64_t k_uptime_get(void);

/* Behaviors. */
struct zmk_behavior_binding {
    const char *behavior_dev;
    uint32_t param1;
    uint32_t param2;
};
struct zmk_behavior_binding_event {
    uint32_t position;
    int64_t timestamp;
    uint8_t source;
};
#define ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL 255
#define ZMK_VIRTUAL_KEY_POSITION_BEHAVIOR_INPUT_PROCESSOR(listener, processor)                     \
    (1000 + (listener) * 16 + (processor))
int zmk_behavior_invoke_binding(const struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed);

/* The Ctrl/GUI swap state of the selected endpoint doubles as "macOS mode". */
bool cg_toggle_is_enabled(void);

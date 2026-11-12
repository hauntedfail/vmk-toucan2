/* SPDX-License-Identifier: MIT */
#pragma once

/* Minimal host ABI for the real resolver, not a replacement resolver. */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONFIG_ZMK_LOG_LEVEL 4
#define CONFIG_ZMK_BEHAVIOR_METADATA 0
#ifndef CONFIG_ZMK_SPLIT
#define CONFIG_ZMK_SPLIT 0
#endif
#define CONFIG_ZMK_BEHAVIOR_HOLD_TAP_MAX_HELD 8
#define CONFIG_ZMK_BEHAVIOR_HOLD_TAP_MAX_CAPTURED_EVENTS 64
#define IS_ENABLED(value) (value)
#define DT_HAS_COMPAT_STATUS_OKAY(compat) 1
/* Fixtures instantiate devices in C; devicetree generation is not under test. */
#define DT_INST_FOREACH_STATUS_OKAY(fn)
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define CONTAINER_OF(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

void host_log(bool error, const char *format, ...);
#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...) host_log(false, __VA_ARGS__)
#define LOG_WRN(...) host_log(false, __VA_ARGS__)
#define LOG_ERR(...) host_log(true, __VA_ARGS__)

struct device {
    const void *config;
    void *data;
};

struct zmk_behavior_binding {
    const char *behavior_dev;
    uint32_t param1;
    uint32_t param2;
};

struct zmk_behavior_binding_event {
    int layer;
    uint32_t position;
    int64_t timestamp;
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
    uint8_t source;
#endif
};

struct behavior_driver_api {
    int (*binding_pressed)(struct zmk_behavior_binding *, struct zmk_behavior_binding_event);
    int (*binding_released)(struct zmk_behavior_binding *, struct zmk_behavior_binding_event);
};
#define ZMK_BEHAVIOR_OPAQUE 0
const struct device *zmk_behavior_get_binding(const char *name);
int zmk_behavior_invoke_binding(struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed);

struct k_work {
    void (*handler)(struct k_work *);
};
/* Busy bits from the pinned Zephyr include/zephyr/kernel.h. */
#define K_WORK_RUNNING (1 << 0)
#define K_WORK_CANCELING (1 << 1)
struct k_work_delayable {
    struct k_work work;
    int64_t due;
    bool pending;
    bool queued;
    bool running;
};
typedef int64_t k_timeout_t;
#define K_MSEC(ms) ((k_timeout_t)(ms))
#define K_NO_WAIT K_MSEC(0)
int64_t k_uptime_get(void);
void k_msleep(int32_t ms);
void k_work_init_delayable(struct k_work_delayable *, void (*handler)(struct k_work *));
int k_work_schedule(struct k_work_delayable *, k_timeout_t);
int k_work_cancel_delayable(struct k_work_delayable *);
static inline struct k_work_delayable *k_work_delayable_from_work(struct k_work *work) {
    return CONTAINER_OF(work, struct k_work_delayable, work);
}

/* Same header/data wrapper shape and capture/raise-at semantics as ZMK v0.3. */
struct zmk_event_type {
    const char *name;
};
typedef struct {
    const struct zmk_event_type *event;
    uint8_t last_listener_index;
} zmk_event_t;
struct zmk_listener {
    int (*callback)(const zmk_event_t *);
};
#define ZMK_EV_EVENT_BUBBLE 0
#define ZMK_EV_EVENT_HANDLED 1
#define ZMK_EV_EVENT_CAPTURED 2
#define ZMK_LISTENER(name, fn) const struct zmk_listener zmk_listener_##name = {.callback = fn}
#define ZMK_SUBSCRIPTION(name, event)
#define ZMK_EVENT_RAISE_AT(ev, name) \
    zmk_event_manager_raise_at(&(ev).header, &zmk_listener_##name)
int zmk_event_manager_raise_at(zmk_event_t *, const struct zmk_listener *);

#define ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL UINT8_MAX
struct zmk_position_state_changed {
    uint8_t source;
    uint32_t position;
    bool state;
    int64_t timestamp;
};
struct zmk_position_state_changed_event {
    zmk_event_t header;
    struct zmk_position_state_changed data;
};
struct zmk_keycode_state_changed {
    uint16_t usage_page;
    uint32_t keycode;
    uint8_t implicit_modifiers;
    uint8_t explicit_modifiers;
    bool state;
    int64_t timestamp;
};
struct zmk_keycode_state_changed_event {
    zmk_event_t header;
    struct zmk_keycode_state_changed data;
};
extern const struct zmk_event_type host_position_event_type;
extern const struct zmk_event_type host_keycode_event_type;
static inline struct zmk_position_state_changed *
as_zmk_position_state_changed(const zmk_event_t *event) {
    return event->event == &host_position_event_type
               ? &((struct zmk_position_state_changed_event *)event)->data
               : NULL;
}
static inline struct zmk_keycode_state_changed *
as_zmk_keycode_state_changed(const zmk_event_t *event) {
    return event->event == &host_keycode_event_type
               ? &((struct zmk_keycode_state_changed_event *)event)->data
               : NULL;
}
static inline struct zmk_position_state_changed_event
copy_raised_zmk_position_state_changed(const struct zmk_position_state_changed *event) {
    return *CONTAINER_OF(event, struct zmk_position_state_changed_event, data);
}
static inline struct zmk_keycode_state_changed_event
copy_raised_zmk_keycode_state_changed(const struct zmk_keycode_state_changed *event) {
    return *CONTAINER_OF(event, struct zmk_keycode_state_changed_event, data);
}
#define HID_USAGE_KEY 0x07
static inline bool is_mod(uint16_t page, uint32_t key) {
    return page == HID_USAGE_KEY && key >= 0xe0 && key <= 0xe7;
}

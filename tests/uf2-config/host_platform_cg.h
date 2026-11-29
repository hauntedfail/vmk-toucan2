/* SPDX-License-Identifier: MIT */
#pragma once

/* Combined minimal host ABI for CG toggle + zoom + nav + swipe + double-tap UF2 consumer tests. */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#define CONFIG_ZMK_SPLIT 1
#define CONFIG_ZMK_SPLIT_ROLE_CENTRAL 1
#define CONFIG_SETTINGS 1
#define CONFIG_ZMK_LOG_LEVEL 4
#define CONFIG_ZMK_BEHAVIOR_METADATA 0
#define CONFIG_ZMK_USB_BOOT 0
#define CONFIG_ZMK_CG_TOGGLE 1
#define CONFIG_ZMK_CG_TOGGLE_DEBUG 0
#define CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS 1000
#define CONFIG_VMK_UF2_CONFIG 1
#define CONFIG_APPLICATION_INIT_PRIORITY 90
#define IS_ENABLED(value) (value)
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define CONTAINER_OF(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#define BUILD_ASSERT(condition, ...) _Static_assert(condition, "" __VA_ARGS__)

#define DT_HAS_COMPAT_STATUS_OKAY(compat) 1
#define DT_INST_FOREACH_STATUS_OKAY(fn)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_INF(...)
#define LOG_WRN(...)
#define LOG_ERR(...)

struct device {
    const void *config;
    void *data;
};

typedef long atomic_t;
typedef long atomic_val_t;
static inline bool atomic_cas(atomic_t *target, atomic_val_t old_value, atomic_val_t new_value) {
    if (*target != old_value) {
        return false;
    }
    *target = new_value;
    return true;
}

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
bool k_work_delayable_is_pending(const struct k_work_delayable *work);
int k_work_cancel_delayable(struct k_work_delayable *work);
static inline struct k_work_delayable *k_work_delayable_from_work(struct k_work *work) {
    return CONTAINER_OF(work, struct k_work_delayable, work);
}
int64_t k_uptime_get(void);

typedef ssize_t (*settings_read_cb)(void *cb_arg, void *data, size_t len);
typedef int (*host_settings_set_fn)(const char *name, size_t len, settings_read_cb read_cb,
                                    void *cb_arg);
int settings_save_one(const char *name, const void *value, size_t len);
int settings_name_steq(const char *name, const char *key, const char **next);
#define SETTINGS_STATIC_HANDLER_DEFINE(_hname, _tree, _get, _set, _commit, _export)                \
    static const host_settings_set_fn host_settings_set = _set
#define SYS_INIT(_fn, _level, _priority) static int (*const host_sys_init)(void) = _fn

enum zmk_activity_state { ZMK_ACTIVITY_ACTIVE, ZMK_ACTIVITY_IDLE, ZMK_ACTIVITY_SLEEP };
struct zmk_activity_state_changed {
    enum zmk_activity_state state;
};
typedef struct zmk_event {
    bool is_activity;
    struct zmk_activity_state_changed activity;
} zmk_event_t;
static inline const struct zmk_activity_state_changed *
as_zmk_activity_state_changed(const zmk_event_t *eh) {
    return eh->is_activity ? &eh->activity : NULL;
}
#define ZMK_EV_EVENT_BUBBLE 0
#define ZMK_LISTENER(_mod, _cb) static int (*const host_listener)(const zmk_event_t *eh) = _cb
#define ZMK_SUBSCRIPTION(_mod, _ev) struct host_subscription_##_mod##_##_ev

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
int zmk_behavior_invoke_binding(const struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed);
int raise_zmk_keycode_state_changed_from_encoded(uint32_t encoded, bool pressed, int64_t timestamp);

#define ZMK_ENDPOINT_COUNT 6
enum zmk_transport { ZMK_TRANSPORT_USB, ZMK_TRANSPORT_BLE };
struct zmk_endpoint_instance {
    enum zmk_transport transport;
    union {
        struct {
            int profile_index;
        } ble;
    };
};
struct zmk_endpoint_instance zmk_endpoints_selected(void);
int zmk_endpoint_instance_to_index(struct zmk_endpoint_instance endpoint);
int zmk_endpoints_send_report(uint16_t usage_page);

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
#define ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL 255
#define ZMK_VIRTUAL_KEY_POSITION_BEHAVIOR_INPUT_PROCESSOR(listener, processor)                     \
    (1000 + (listener) * 16 + (processor))

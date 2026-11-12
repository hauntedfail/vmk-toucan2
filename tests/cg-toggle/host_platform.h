/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Minimal host ABI for the real src/cg_toggle.c. It is force-included by
 * scripts/test-cg-toggle.sh; the production #include lines resolve to empty
 * files. Nothing here re-implements the Ctrl/GUI swap state.
 */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifndef CONFIG_ZMK_SPLIT
#define CONFIG_ZMK_SPLIT 1
#endif
#ifndef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
#define CONFIG_ZMK_SPLIT_ROLE_CENTRAL 1
#endif
#define CONFIG_SETTINGS 1
#define CONFIG_ZMK_LOG_LEVEL 4
#define CONFIG_ZMK_BEHAVIOR_METADATA 0
#define CONFIG_ZMK_USB_BOOT 0
#define CONFIG_ZMK_CG_TOGGLE_DEBUG 0
#define CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS 1000
#define CONFIG_APPLICATION_INIT_PRIORITY 90
#define IS_ENABLED(value) (value)
#define BUILD_ASSERT(condition, ...) _Static_assert(condition, "" __VA_ARGS__)

/* Fixtures instantiate the behavior devices in C; devicetree is not under test. */
#define DT_HAS_COMPAT_STATUS_OKAY(compat) 1
#define DT_INST_FOREACH_STATUS_OKAY(fn)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_INF(...)
#define LOG_WRN(...)
#define LOG_ERR(...)

/* Delayed work: the test decides when the "timer" fires. */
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

/* Settings: the handler and init function are exposed to the test by name. */
typedef ssize_t (*settings_read_cb)(void *cb_arg, void *data, size_t len);
typedef int (*host_settings_set_fn)(const char *name, size_t len, settings_read_cb read_cb,
                                    void *cb_arg);
int settings_save_one(const char *name, const void *value, size_t len);
int settings_name_steq(const char *name, const char *key, const char **next);
#define SETTINGS_STATIC_HANDLER_DEFINE(_hname, _tree, _get, _set, _commit, _export)                \
    static const host_settings_set_fn host_settings_set = _set
#define SYS_INIT(_fn, _level, _priority) static int (*const host_sys_init)(void) = _fn

/* Events: only the activity event is modelled. */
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

/* Behaviors. */
struct device {
    const void *config;
};
struct zmk_behavior_binding {
    const char *behavior_dev;
};
struct zmk_behavior_binding_event {
    uint32_t position;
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

/* The keyboard report, as far as src/cg_toggle_report.c looks at it. */
struct zmk_hid_keyboard_report_body {
    uint8_t modifiers;
    uint8_t _reserved;
    uint8_t keys[6];
} __attribute__((packed));
struct zmk_hid_keyboard_report {
    uint8_t report_id;
    struct zmk_hid_keyboard_report_body body;
} __attribute__((packed));

/*
 * Endpoints: USB plus five BLE profiles, as on the Toucan2 central, numbered
 * as ZMK's zmk_endpoint_instance_to_index() numbers them. The count is checked
 * against the real build by scripts/verify-build.sh.
 */
enum zmk_transport { ZMK_TRANSPORT_USB, ZMK_TRANSPORT_BLE };
struct zmk_endpoint_instance {
    enum zmk_transport transport;
    struct {
        int profile_index;
    } ble;
};
#define ZMK_ENDPOINT_COUNT 6
struct zmk_endpoint_instance zmk_endpoints_selected(void);
int zmk_endpoint_instance_to_index(struct zmk_endpoint_instance endpoint);
int zmk_endpoints_send_report(uint16_t usage_page);
#define HID_USAGE_KEY 0x07

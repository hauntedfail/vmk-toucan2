/*
 * Host test platform stubs for src/split_bt_central_vmk.c and
 * src/split_bt_peripheral_vmk.c.
 *
 * SPDX-License-Identifier: MIT
 */

#ifndef VMK_SPLIT_RECONNECT_HOST_PLATFORM_H
#define VMK_SPLIT_RECONNECT_HOST_PLATFORM_H

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define ARG_UNUSED(x) ((void)(x))
#define BIT(n) (1UL << (n))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

#define IS_ENABLED(cfg) (cfg)
#define CONFIG_ZMK_LOG_LEVEL 0
#define CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS 1
#define CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING 1
#define CONFIG_ZMK_SPLIT_BLE_CENTRAL_POSITION_QUEUE_SIZE 64
#define CONFIG_ZMK_SPLIT_BLE_CENTRAL_SPLIT_RUN_QUEUE_SIZE 5
#define CONFIG_ZMK_SPLIT_BLE_CENTRAL_SPLIT_RUN_STACK_SIZE 512
#define CONFIG_ZMK_SPLIT_BLE_PREF_INT 6
#define CONFIG_ZMK_SPLIT_BLE_PREF_LATENCY 30
#define CONFIG_ZMK_SPLIT_BLE_PREF_TIMEOUT 400
#define CONFIG_ZMK_SPLIT_BLE_PRIORITY 1
#define CONFIG_ZMK_BLE_THREAD_PRIORITY 5
#define CONFIG_ZMK_BLE_INIT_PRIORITY 50
#define CONFIG_ZMK_INPUT_SPLIT 1
#define CONFIG_ZMK_SPLIT_PERIPHERAL_HID_INDICATORS 0
#define CONFIG_ZMK_BLE_CLEAR_BONDS_ON_START 0
#define CONFIG_SETTINGS 0
#define ZMK_KEYMAP_HAS_SENSORS 0
#define ZMK_SPLIT_BLE_PERIPHERAL_COUNT 1

#define DT_FOREACH_STATUS_OKAY(compat, fn) fn(0)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...) ((void)0)
#define LOG_INF(...) ((void)0)
#define LOG_WRN(...) ((void)0)
#define LOG_ERR(...) ((void)0)
#define LOG_HEXDUMP_DBG(...) ((void)0)

#define SYS_INIT(...)
#define ZMK_LISTENER(...)
#define ZMK_SUBSCRIPTION(...)
#define ZMK_SPLIT_TRANSPORT_CENTRAL_REGISTER(name, api_ptr, prio)                                  \
    static const struct zmk_split_transport_central name = {.api = (api_ptr)}
#define ZMK_SPLIT_TRANSPORT_PERIPHERAL_REGISTER(name, api_ptr, prio)                               \
    static struct zmk_split_transport_peripheral name = {.api = (api_ptr)}

typedef struct {
    int64_t ticks;
} k_timeout_t;

#define K_NO_WAIT ((k_timeout_t){0})
#define K_MSEC(ms) ((k_timeout_t){(int64_t)(ms)})

struct k_work;
typedef void (*k_work_handler_t)(struct k_work *work);

struct k_work {
    k_work_handler_t handler;
};

struct k_work_delayable {
    struct k_work work;
    bool pending;
    int64_t delay_ms;
};

struct k_work_q {
    int unused;
};

struct k_msgq {
    uint8_t *buf;
    size_t msg_size;
    size_t max_msgs;
    size_t head;
    size_t tail;
    size_t used;
};

#define K_WORK_DEFINE(name, fn) struct k_work name = {.handler = (fn)}
#define K_WORK_DELAYABLE_DEFINE(name, fn)                                                          \
    struct k_work_delayable name = {.work = {.handler = (fn)}, .pending = false, .delay_ms = 0}
#define K_THREAD_STACK_DEFINE(name, sz) uint8_t name[(sz)]
#define K_THREAD_STACK_SIZEOF(name) sizeof(name)
#define K_MSGQ_DEFINE(name, msg_sz, max_n, align)                                                  \
    static uint8_t _msgq_buf_##name[(msg_sz) * (max_n)];                                           \
    static struct k_msgq name = {.buf = _msgq_buf_##name,                                          \
                                 .msg_size = (msg_sz),                                             \
                                 .max_msgs = (max_n),                                              \
                                 .head = 0,                                                        \
                                 .tail = 0,                                                        \
                                 .used = 0}

static inline int k_msgq_put(struct k_msgq *q, const void *data, k_timeout_t timeout) {
    ARG_UNUSED(timeout);
    if (q->used >= q->max_msgs) {
        return -EAGAIN;
    }
    memcpy(q->buf + (q->tail * q->msg_size), data, q->msg_size);
    q->tail = (q->tail + 1U) % q->max_msgs;
    q->used++;
    return 0;
}

static inline int k_msgq_get(struct k_msgq *q, void *data, k_timeout_t timeout) {
    ARG_UNUSED(timeout);
    if (q->used == 0) {
        return -ENOMSG;
    }
    memcpy(data, q->buf + (q->head * q->msg_size), q->msg_size);
    q->head = (q->head + 1U) % q->max_msgs;
    q->used--;
    return 0;
}

static inline void k_work_queue_start(struct k_work_q *q, uint8_t *stack, size_t stack_sz,
                                      int prio, const void *cfg) {
    ARG_UNUSED(q);
    ARG_UNUSED(stack);
    ARG_UNUSED(stack_sz);
    ARG_UNUSED(prio);
    ARG_UNUSED(cfg);
}

int k_work_submit(struct k_work *work);
int k_work_submit_to_queue(struct k_work_q *q, struct k_work *work);
int k_work_reschedule(struct k_work_delayable *dwork, k_timeout_t delay);
int k_work_cancel_delayable(struct k_work_delayable *dwork);

/* Minimal Zephyr Bluetooth stubs */
#define BT_ID_DEFAULT 0
#define BT_ADDR_LE_STR_LEN 30
#define BT_UUID_STR_LEN 37
#define BT_CONN_ROLE_CENTRAL 0
#define BT_CONN_ROLE_PERIPHERAL 1
#define BT_CONN_TYPE_LE 1
#define BT_HCI_ERR_REMOTE_USER_TERM_CONN 0x13
#define BT_HCI_ERR_ADV_TIMEOUT 0x3c
#define BT_HCI_ERR_CONN_FAIL_TO_ESTAB 0x3e
#define BT_HCI_OP_LE_CREATE_CONN 0x200d
#define BT_GAP_ADV_TYPE_ADV_IND 0x00
#define BT_GAP_ADV_TYPE_ADV_DIRECT_IND 0x01
#define BT_DATA_FLAGS 0x01
#define BT_DATA_UUID16_SOME 0x02
#define BT_DATA_UUID128_SOME 0x06
#define BT_DATA_UUID128_ALL 0x07
#define BT_LE_AD_GENERAL 0x02
#define BT_LE_AD_NO_BREDR 0x04
#define BT_LE_SCAN_TYPE_PASSIVE 0x00
#define BT_LE_SCAN_OPT_NONE 0
#define BT_LE_SCAN_OPT_FILTER_DUPLICATE BIT(0)
#define BT_GAP_SCAN_FAST_INTERVAL 0x0060
#define BT_GAP_SCAN_FAST_WINDOW 0x0030
#define BT_GATT_ITER_STOP 0
#define BT_GATT_ITER_CONTINUE 1
#define BT_GATT_DISCOVER_PRIMARY 0
#define BT_GATT_DISCOVER_CHARACTERISTIC 2
#define BT_GATT_DISCOVER_STD_CHAR_DESC 4
#define BT_GATT_CCC_NOTIFY 0x0001
#define BT_GATT_SUBSCRIBE_FLAG_VOLATILE 0
#define BT_GATT_SUBSCRIBE_FLAG_NO_RESUB 1
#define BT_SECURITY_L1 1
#define BT_SECURITY_L2 2

typedef long atomic_t;
static inline void atomic_set(atomic_t *target, atomic_t value) { *target = value; }
static inline void atomic_set_bit(atomic_t *target, int bit) { *target |= (atomic_t)BIT(bit); }
static inline bool atomic_test_bit(const atomic_t *target, int bit) {
    return ((*target) & (atomic_t)BIT(bit)) != 0;
}

#define BT_DATA_BYTES(t, ...) {.type = (t)}

typedef uint8_t bt_security_t;
enum bt_security_err { BT_SECURITY_ERR_SUCCESS = 0, BT_SECURITY_ERR_AUTH_FAIL = 1 };

typedef struct {
    uint8_t type;
    uint8_t val[6];
} bt_addr_le_t;

static const bt_addr_le_t _bt_addr_le_none = {0, {0, 0, 0, 0, 0, 0}};
#define BT_ADDR_LE_NONE (&_bt_addr_le_none)
#define bt_addr_le_none _bt_addr_le_none

static inline int bt_addr_le_cmp(const bt_addr_le_t *a, const bt_addr_le_t *b) {
    return memcmp(a, b, sizeof(bt_addr_le_t));
}
static inline void bt_addr_le_copy(bt_addr_le_t *dst, const bt_addr_le_t *src) {
    memcpy(dst, src, sizeof(bt_addr_le_t));
}
static inline int bt_addr_le_to_str(const bt_addr_le_t *addr, char *str, size_t len) {
    ARG_UNUSED(addr);
    if (len > 0) {
        str[0] = '\0';
    }
    return 0;
}

struct bt_uuid {
    uint8_t type;
};
struct bt_uuid_128 {
    struct bt_uuid uuid;
    uint8_t val[16];
};
#define BT_UUID_INIT_128(...) {.uuid = {.type = 2}, .val = {__VA_ARGS__}}
#define BT_UUID_DECLARE_128(...) (&((struct bt_uuid_128){.uuid = {.type = 2}, .val = {__VA_ARGS__}}).uuid)
static const struct bt_uuid _uuid_ccc = {1};
static const struct bt_uuid _uuid_cpf = {2};
static const struct bt_uuid _uuid_bas = {3};
#define BT_UUID_GATT_CCC (&_uuid_ccc)
#define BT_UUID_GATT_CPF (&_uuid_cpf)
#define BT_UUID_BAS_BATTERY_LEVEL (&_uuid_bas)

static inline int bt_uuid_cmp(const struct bt_uuid *u1, const struct bt_uuid *u2) {
    if (u1 == u2) {
        return 0;
    }
    if (!u1 || !u2 || u1->type != u2->type) {
        return 1;
    }
    if (u1->type == 2) {
        const struct bt_uuid_128 *a = (const struct bt_uuid_128 *)u1;
        const struct bt_uuid_128 *b = (const struct bt_uuid_128 *)u2;
        return memcmp(a->val, b->val, sizeof(a->val));
    }
    return 1;
}
static inline bool bt_uuid_create(struct bt_uuid *uuid, const uint8_t *data, uint8_t data_len) {
    ARG_UNUSED(uuid);
    ARG_UNUSED(data);
    ARG_UNUSED(data_len);
    return true;
}
static inline void bt_uuid_to_str(const struct bt_uuid *uuid, char *str, size_t len) {
    ARG_UNUSED(uuid);
    if (len > 0) {
        str[0] = '\0';
    }
}

struct bt_conn_le_phy_info {
    uint8_t rx_phy;
};
struct bt_conn_le_info {
    uint16_t interval;
    uint16_t latency;
    const struct bt_conn_le_phy_info *phy;
};
struct bt_conn_info {
    uint8_t role;
    struct bt_conn_le_info le;
};

struct bt_conn {
    uint8_t role;
    bt_addr_le_t dst;
    int ref;
};

struct bt_le_scan_param {
    uint8_t type;
    uint8_t options;
    uint16_t interval;
    uint16_t window;
};

struct bt_le_adv_param {
    uint32_t options;
    bool low_duty;
    bt_addr_le_t peer;
};

struct bt_data {
    uint8_t type;
    uint8_t data_len;
    const uint8_t *data;
};

struct net_buf_simple {
    uint16_t len;
};

struct bt_le_conn_param {
    uint16_t interval_min;
    uint16_t interval_max;
    uint16_t latency;
    uint16_t timeout;
};
#define BT_LE_CONN_PARAM(min, max, lat, to)                                                        \
    (&((struct bt_le_conn_param){(min), (max), (lat), (to)}))
#define BT_CONN_LE_CREATE_CONN ((const void *)1)

#define BT_LE_ADV_CONN (&((struct bt_le_adv_param){.options = 0, .low_duty = false}))
#define BT_LE_ADV_CONN_DIR(p)                                                                      \
    (&((struct bt_le_adv_param){.options = 1, .low_duty = false, .peer = *(p)}))
#define BT_LE_ADV_CONN_DIR_LOW_DUTY(p)                                                             \
    (&((struct bt_le_adv_param){.options = 1, .low_duty = true, .peer = *(p)}))

struct bt_bond_info {
    bt_addr_le_t addr;
};

struct bt_gatt_attr {
    uint16_t handle;
    void *user_data;
};
struct bt_gatt_chrc {
    const struct bt_uuid *uuid;
    uint16_t value_handle;
};
struct bt_gatt_cpf {
    uint16_t description;
};
struct bt_gatt_discover_params;
typedef uint8_t (*bt_gatt_discover_func_t)(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                                           struct bt_gatt_discover_params *params);
struct bt_gatt_discover_params {
    const struct bt_uuid *uuid;
    bt_gatt_discover_func_t func;
    uint16_t start_handle;
    uint16_t end_handle;
    uint8_t type;
};
struct bt_gatt_subscribe_params;
typedef uint8_t (*bt_gatt_notify_func_t)(struct bt_conn *conn,
                                         struct bt_gatt_subscribe_params *params, const void *data,
                                         uint16_t length);
typedef void (*bt_gatt_subscribe_func_t)(struct bt_conn *conn, uint8_t err,
                                         struct bt_gatt_subscribe_params *params);
struct bt_gatt_subscribe_params {
    bt_gatt_notify_func_t notify;
    bt_gatt_subscribe_func_t subscribe;
    struct bt_gatt_discover_params *disc_params;
    uint16_t value_handle;
    uint16_t ccc_handle;
    uint16_t end_handle;
    uint16_t value;
    atomic_t flags[1];
};
struct bt_gatt_read_params;
typedef uint8_t (*bt_gatt_read_func_t)(struct bt_conn *conn, uint8_t err,
                                       struct bt_gatt_read_params *params, const void *data,
                                       uint16_t length);
struct bt_gatt_read_params {
    bt_gatt_read_func_t func;
    size_t handle_count;
    struct {
        uint16_t handle;
        uint16_t offset;
    } single;
};

static inline uint16_t bt_gatt_attr_value_handle(const struct bt_gatt_attr *attr) {
    return (uint16_t)(attr->handle + 1U);
}

struct bt_conn_cb {
    void (*connected)(struct bt_conn *conn, uint8_t err);
    void (*disconnected)(struct bt_conn *conn, uint8_t reason);
    void (*security_changed)(struct bt_conn *conn, bt_security_t level, enum bt_security_err err);
    void (*le_param_updated)(struct bt_conn *conn, uint16_t interval, uint16_t latency,
                             uint16_t timeout);
};

struct bt_conn_auth_info_cb {
    void (*pairing_complete)(struct bt_conn *conn, bool bonded);
};

typedef void bt_le_scan_cb_t(const bt_addr_le_t *addr, int8_t rssi, uint8_t adv_type,
                             struct net_buf_simple *buf);

int bt_enable(void *cb);
void bt_conn_cb_register(struct bt_conn_cb *cb);
int bt_conn_auth_info_cb_register(struct bt_conn_auth_info_cb *cb);
const bt_addr_le_t *bt_conn_get_dst(const struct bt_conn *conn);
int bt_conn_get_info(const struct bt_conn *conn, struct bt_conn_info *info);
bt_security_t bt_conn_get_security(const struct bt_conn *conn);
int bt_conn_set_security(struct bt_conn *conn, bt_security_t sec);
void bt_conn_unref(struct bt_conn *conn);
int bt_conn_disconnect(struct bt_conn *conn, uint8_t reason);
void bt_conn_foreach(int type, void (*func)(struct bt_conn *conn, void *data), void *data);
int bt_conn_le_create(const bt_addr_le_t *peer, const void *create_param,
                      const struct bt_le_conn_param *conn_param, struct bt_conn **conn);
int bt_le_scan_start(const struct bt_le_scan_param *param, bt_le_scan_cb_t cb);
int bt_le_scan_stop(void);
int bt_le_adv_start(const struct bt_le_adv_param *param, const struct bt_data *ad, size_t ad_len,
                    const struct bt_data *sd, size_t sd_len);
int bt_le_adv_stop(void);
void bt_foreach_bond(uint8_t id, void (*func)(const struct bt_bond_info *info, void *user_data),
                     void *user_data);
int bt_unpair(uint8_t id, const bt_addr_le_t *addr);
void bt_data_parse(struct net_buf_simple *ad,
                   bool (*func)(struct bt_data *data, void *user_data), void *user_data);
int bt_gatt_discover(struct bt_conn *conn, struct bt_gatt_discover_params *params);
int bt_gatt_subscribe(struct bt_conn *conn, struct bt_gatt_subscribe_params *params);
int bt_gatt_read(struct bt_conn *conn, struct bt_gatt_read_params *params);
int bt_gatt_write_without_response(struct bt_conn *conn, uint16_t handle, const void *data,
                                   uint16_t length, bool sign);

/* Minimal ZMK split transport types */
#define ZMK_SPLIT_BT_SERVICE_UUID 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
#define ZMK_SPLIT_BT_CHAR_POSITION_STATE_UUID 2, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
#define ZMK_SPLIT_BT_CHAR_RUN_BEHAVIOR_UUID 3, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
#define ZMK_SPLIT_BT_SELECT_PHYS_LAYOUT_UUID 4, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
#define ZMK_SPLIT_BT_INPUT_EVENT_UUID 5, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16

typedef struct {
    int kind;
} zmk_event_t;
#define ZMK_EV_EVENT_BUBBLE 0

struct zmk_split_peripheral_status_changed {
    bool connected;
};
int raise_zmk_split_peripheral_status_changed(struct zmk_split_peripheral_status_changed ev);

static inline const void *as_zmk_physical_layout_selection_changed(const zmk_event_t *eh) {
    ARG_UNUSED(eh);
    return NULL;
}
static inline uint8_t zmk_physical_layouts_get_selected(void) { return 0; }

enum zmk_split_transport_connections_status {
    ZMK_SPLIT_TRANSPORT_CONNECTIONS_STATUS_DISCONNECTED,
    ZMK_SPLIT_TRANSPORT_CONNECTIONS_STATUS_SOME_CONNECTED,
    ZMK_SPLIT_TRANSPORT_CONNECTIONS_STATUS_ALL_CONNECTED,
};

struct zmk_split_transport_status {
    bool available;
    bool enabled;
    enum zmk_split_transport_connections_status connections;
};

enum zmk_split_transport_central_command_type {
    ZMK_SPLIT_TRANSPORT_CENTRAL_CMD_TYPE_INVOKE_BEHAVIOR,
    ZMK_SPLIT_TRANSPORT_CENTRAL_CMD_TYPE_SET_PHYSICAL_LAYOUT,
    ZMK_SPLIT_TRANSPORT_CENTRAL_CMD_TYPE_SET_HID_INDICATORS,
    ZMK_SPLIT_TRANSPORT_CENTRAL_CMD_TYPE_POLL_EVENTS,
};

struct zmk_split_transport_central_command {
    enum zmk_split_transport_central_command_type type;
    union {
        struct {
            uint32_t param1;
            uint32_t param2;
            uint32_t position;
            uint8_t event_source;
            uint8_t state;
            char behavior_dev[16];
        } invoke_behavior;
        struct {
            uint8_t layout_idx;
        } set_physical_layout;
    } data;
};

struct zmk_split_run_behavior_payload {
    struct {
        uint32_t param1;
        uint32_t param2;
        uint32_t position;
        uint8_t source;
        uint8_t state;
    } data;
    char behavior_dev[16];
};

enum zmk_split_transport_peripheral_event_type {
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_KEY_POSITION_EVENT,
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT,
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_BATTERY_EVENT,
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_SENSOR_EVENT,
};

struct zmk_split_transport_peripheral_event {
    enum zmk_split_transport_peripheral_event_type type;
    union {
        struct {
            uint32_t position;
            bool pressed;
        } key_position_event;
        struct {
            uint8_t reg;
            bool sync;
            uint8_t type;
            uint16_t code;
            int32_t value;
        } input_event;
        struct {
            uint8_t level;
        } battery_event;
    } data;
};

struct zmk_split_input_event_payload {
    uint8_t reg;
    uint8_t type;
    uint16_t code;
    int32_t value;
    uint8_t sync;
};

struct zmk_split_transport_central;
typedef int (*zmk_split_transport_central_status_changed_cb_t)(
    const struct zmk_split_transport_central *transport, struct zmk_split_transport_status status);

struct zmk_split_transport_central_api {
    int (*send_command)(uint8_t source, struct zmk_split_transport_central_command cmd);
    int (*get_available_source_ids)(uint8_t *sources);
    int (*set_enabled)(bool enabled);
    int (*set_status_callback)(zmk_split_transport_central_status_changed_cb_t cb);
    struct zmk_split_transport_status (*get_status)(void);
};

struct zmk_split_transport_central {
    const struct zmk_split_transport_central_api *api;
};

struct zmk_split_transport_peripheral;
typedef int (*zmk_split_transport_peripheral_status_changed_cb_t)(
    const struct zmk_split_transport_peripheral *transport,
    struct zmk_split_transport_status status);

struct zmk_split_transport_peripheral_api {
    int (*report_event)(const struct zmk_split_transport_peripheral_event *event);
    int (*set_enabled)(bool enabled);
    int (*set_status_callback)(zmk_split_transport_peripheral_status_changed_cb_t cb);
    struct zmk_split_transport_status (*get_status)(void);
};

struct zmk_split_transport_peripheral {
    const struct zmk_split_transport_peripheral_api *api;
};

int zmk_ble_put_peripheral_addr(const bt_addr_le_t *addr);
int zmk_split_transport_central_peripheral_event_handler(
    const struct zmk_split_transport_central *transport, uint8_t source,
    struct zmk_split_transport_peripheral_event ev);
int zmk_split_transport_peripheral_bt_report_event(
    const struct zmk_split_transport_peripheral_event *ev);

#endif /* VMK_SPLIT_RECONNECT_HOST_PLATFORM_H */

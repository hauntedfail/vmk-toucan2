/*
 * Host unit tests for src/split_bt_central_vmk.c (compiled for real).
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <string.h>

#include "../../src/split_bt_central_vmk.c"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static struct bt_conn_le_phy_info default_phy = {.rx_phy = 2};
static int scan_start_calls;
static int scan_start_err;
static uint8_t last_scan_options;
static int scan_stop_calls;
static int scan_stop_err;
static int create_conn_calls;
static int create_conn_err;
static struct bt_conn *create_conn_target;
static int gatt_discover_calls;
static int gatt_discover_err;
static int disconnect_calls;
static struct bt_conn *last_disconnected;
static int battery_events_count;
static uint8_t last_battery_source;
static uint8_t last_battery_level;

int k_work_submit(struct k_work *work) {
    if (work && work->handler) {
        work->handler(work);
    }
    return 1;
}

int k_work_submit_to_queue(struct k_work_q *q, struct k_work *work) {
    ARG_UNUSED(q);
    return k_work_submit(work);
}

int k_work_reschedule(struct k_work_delayable *dwork, k_timeout_t delay) {
    dwork->pending = true;
    dwork->delay_ms = delay.ticks;
    return 1;
}

int k_work_cancel_delayable(struct k_work_delayable *dwork) {
    dwork->pending = false;
    dwork->delay_ms = 0;
    return 0;
}

static void run_delayable(struct k_work_delayable *dwork) {
    if (!dwork->pending) {
        return;
    }
    dwork->pending = false;
    dwork->delay_ms = 0;
    dwork->work.handler(&dwork->work);
}

int bt_enable(void *cb) {
    ARG_UNUSED(cb);
    return 0;
}
void bt_conn_cb_register(struct bt_conn_cb *cb) { ARG_UNUSED(cb); }
int bt_conn_auth_info_cb_register(struct bt_conn_auth_info_cb *cb) {
    ARG_UNUSED(cb);
    return 0;
}
const bt_addr_le_t *bt_conn_get_dst(const struct bt_conn *conn) { return &conn->dst; }
int bt_conn_get_info(const struct bt_conn *conn, struct bt_conn_info *info) {
    info->role = conn->role;
    info->le.interval = 6;
    info->le.latency = 30;
    info->le.phy = &default_phy;
    return 0;
}
bt_security_t bt_conn_get_security(const struct bt_conn *conn) {
    ARG_UNUSED(conn);
    return BT_SECURITY_L2;
}
void bt_conn_unref(struct bt_conn *conn) {
    if (conn) {
        conn->ref--;
    }
}
int bt_conn_disconnect(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(reason);
    disconnect_calls++;
    last_disconnected = conn;
    return 0;
}
void bt_conn_foreach(int type, void (*func)(struct bt_conn *conn, void *data), void *data) {
    ARG_UNUSED(type);
    ARG_UNUSED(func);
    ARG_UNUSED(data);
}
int bt_conn_le_create(const bt_addr_le_t *peer, const void *create_param,
                      const struct bt_le_conn_param *conn_param, struct bt_conn **conn) {
    ARG_UNUSED(peer);
    ARG_UNUSED(create_param);
    ARG_UNUSED(conn_param);
    create_conn_calls++;
    if (create_conn_err < 0) {
        return create_conn_err;
    }
    *conn = create_conn_target;
    if (*conn) {
        (*conn)->ref++;
    }
    return 0;
}
int bt_le_scan_start(const struct bt_le_scan_param *param, bt_le_scan_cb_t cb) {
    ARG_UNUSED(cb);
    scan_start_calls++;
    last_scan_options = param->options;
    return scan_start_err;
}
int bt_le_scan_stop(void) {
    scan_stop_calls++;
    return scan_stop_err;
}
int bt_le_adv_start(const struct bt_le_adv_param *param, const struct bt_data *ad, size_t ad_len,
                    const struct bt_data *sd, size_t sd_len) {
    ARG_UNUSED(param);
    ARG_UNUSED(ad);
    ARG_UNUSED(ad_len);
    ARG_UNUSED(sd);
    ARG_UNUSED(sd_len);
    return 0;
}
int bt_le_adv_stop(void) { return 0; }
void bt_foreach_bond(uint8_t id, void (*func)(const struct bt_bond_info *info, void *user_data),
                     void *user_data) {
    ARG_UNUSED(id);
    ARG_UNUSED(func);
    ARG_UNUSED(user_data);
}
int bt_unpair(uint8_t id, const bt_addr_le_t *addr) {
    ARG_UNUSED(id);
    ARG_UNUSED(addr);
    return 0;
}
void bt_data_parse(struct net_buf_simple *ad,
                   bool (*func)(struct bt_data *data, void *user_data), void *user_data) {
    ARG_UNUSED(ad);
    ARG_UNUSED(func);
    ARG_UNUSED(user_data);
}
int bt_gatt_discover(struct bt_conn *conn, struct bt_gatt_discover_params *params) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);
    gatt_discover_calls++;
    return gatt_discover_err;
}
int bt_gatt_subscribe(struct bt_conn *conn, struct bt_gatt_subscribe_params *params) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);
    return 0;
}
int bt_gatt_read(struct bt_conn *conn, struct bt_gatt_read_params *params) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);
    return 0;
}
int bt_gatt_write_without_response(struct bt_conn *conn, uint16_t handle, const void *data,
                                   uint16_t length, bool sign) {
    ARG_UNUSED(conn);
    ARG_UNUSED(handle);
    ARG_UNUSED(data);
    ARG_UNUSED(length);
    ARG_UNUSED(sign);
    return 0;
}

int zmk_ble_put_peripheral_addr(const bt_addr_le_t *addr) {
    ARG_UNUSED(addr);
    return 0;
}

int zmk_split_transport_central_peripheral_event_handler(
    const struct zmk_split_transport_central *transport, uint8_t source,
    struct zmk_split_transport_peripheral_event ev) {
    ARG_UNUSED(transport);
    if (ev.type == ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_BATTERY_EVENT) {
        battery_events_count++;
        last_battery_source = source;
        last_battery_level = ev.data.battery_event.level;
    }
    return 0;
}

int raise_zmk_split_peripheral_status_changed(struct zmk_split_peripheral_status_changed ev) {
    ARG_UNUSED(ev);
    return 0;
}
int zmk_split_transport_peripheral_bt_report_event(
    const struct zmk_split_transport_peripheral_event *ev) {
    ARG_UNUSED(ev);
    return 0;
}

static void reset_state(void) {
    memset(peripherals, 0, sizeof(peripherals));
    memset(peripheral_input_slots, 0, sizeof(peripheral_input_slots));
    peripheral_event_msgq.head = 0;
    peripheral_event_msgq.tail = 0;
    peripheral_event_msgq.used = 0;
    is_scanning = false;
    is_enabled = true;
    scan_retry_delay_ms = VMK_SCAN_RETRY_INITIAL_MS;
    scan_retry_work.pending = false;
    scan_retry_work.delay_ms = 0;
    discover_retry_work.pending = false;
    discover_retry_work.delay_ms = 0;
    scan_start_calls = 0;
    scan_start_err = 0;
    last_scan_options = 0xFF;
    scan_stop_calls = 0;
    scan_stop_err = 0;
    create_conn_calls = 0;
    create_conn_err = 0;
    create_conn_target = NULL;
    gatt_discover_calls = 0;
    gatt_discover_err = 0;
    disconnect_calls = 0;
    last_disconnected = NULL;
    battery_events_count = 0;
    last_battery_source = 0xFF;
    last_battery_level = 0xFF;
}

static void test_host_disconnect_does_not_emit_oob_battery_event(void) {
    reset_state();
    struct bt_conn periph_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    struct bt_conn host_conn = {.role = BT_CONN_ROLE_PERIPHERAL, .ref = 1};

    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTED;
    peripherals[0].conn = &periph_conn;
    peripherals[0].batt_lvl_subscribe_params.value_handle = 42;

    /* Host disconnects (e.g. Mac sleep): must be ignored completely. */
    split_central_disconnected(&host_conn, 0x13);
    CHECK(battery_events_count == 0);
    CHECK(peripherals[0].state == PERIPHERAL_SLOT_STATE_CONNECTED);
    CHECK(peripherals[0].conn == &periph_conn);
    CHECK(scan_start_calls == 0);

    /* Peripheral disconnects: emits battery 0 for valid source=0, clears handle, scans. */
    split_central_disconnected(&periph_conn, 0x08);
    CHECK(battery_events_count == 1);
    CHECK(last_battery_source == 0);
    CHECK(last_battery_level == 0);
    CHECK(peripherals[0].state == PERIPHERAL_SLOT_STATE_OPEN);
    CHECK(peripherals[0].conn == NULL);
    CHECK(peripherals[0].batt_lvl_subscribe_params.value_handle == 0);
    CHECK(scan_start_calls == 1);
    CHECK(is_scanning);
}

static void test_scan_start_failure_retries_and_omits_duplicate_filter(void) {
    reset_state();
    scan_start_err = -EBUSY;

    CHECK(start_scanning() == -EBUSY);
    CHECK(!is_scanning);
    CHECK(scan_retry_work.pending);
    CHECK(scan_retry_work.delay_ms == VMK_SCAN_RETRY_INITIAL_MS);
    CHECK((last_scan_options & BT_LE_SCAN_OPT_FILTER_DUPLICATE) == 0);

    /* Second failure backs off, still not wedged. */
    run_delayable(&scan_retry_work);
    CHECK(!is_scanning);
    CHECK(scan_retry_work.pending);
    CHECK(scan_retry_work.delay_ms == VMK_SCAN_RETRY_INITIAL_MS * 2U);

    /* Next retry succeeds and resets backoff. */
    scan_start_err = 0;
    run_delayable(&scan_retry_work);
    CHECK(is_scanning);
    CHECK(!scan_retry_work.pending);
    CHECK(scan_retry_delay_ms == VMK_SCAN_RETRY_INITIAL_MS);
}

static void test_eir_found_stop_scan_failure_releases_slot_and_retries(void) {
    reset_state();
    bt_addr_le_t right_addr = {1, {1, 2, 3, 4, 5, 6}};
    scan_stop_err = -EIO;

    CHECK(!split_central_eir_found(&right_addr));
    CHECK(peripherals[0].state == PERIPHERAL_SLOT_STATE_OPEN);
    CHECK(peripherals[0].conn == NULL);
    CHECK(create_conn_calls == 0);
    CHECK(scan_retry_work.pending);

    /* -EALREADY on bt_le_scan_stop() is non-fatal and proceeds to connect. */
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 0};
    create_conn_target = &right_conn;
    scan_stop_err = -EALREADY;
    CHECK(!split_central_eir_found(&right_addr));
    CHECK(create_conn_calls == 1);
    CHECK(peripherals[0].state == PERIPHERAL_SLOT_STATE_CONNECTING);
    CHECK(peripherals[0].conn == &right_conn);
}

static void test_gatt_discover_failure_retries_then_disconnects_on_exhaustion(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTED;
    peripherals[0].conn = &right_conn;
    gatt_discover_err = -ENOMEM;

    split_central_process_connection(&right_conn);
    CHECK(gatt_discover_calls == 1);
    CHECK(discover_retry_work.pending);
    CHECK(disconnect_calls == 0);

    for (unsigned i = 0; i < VMK_DISCOVER_RETRY_MAX - 1U; i++) {
        run_delayable(&discover_retry_work);
        CHECK(discover_retry_work.pending);
        CHECK(disconnect_calls == 0);
    }

    /* Final retry exhausts limit and disconnects so peripheral cleanly reconnects. */
    run_delayable(&discover_retry_work);
    CHECK(!discover_retry_work.pending);
    CHECK(disconnect_calls == 1);
    CHECK(last_disconnected == &right_conn);
}

int main(void) {
    test_host_disconnect_does_not_emit_oob_battery_event();
    test_scan_start_failure_retries_and_omits_duplicate_filter();
    test_eir_found_stop_scan_failure_releases_slot_and_retries();
    test_gatt_discover_failure_retries_then_disconnects_on_exhaustion();

    if (failures != 0) {
        fprintf(stderr, "%d split central reconnect check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split BLE central reconnect hardening (4 cases)\n");
    return 0;
}

/*
 * Host unit tests for src/split_bt_peripheral_vmk.c (compiled for real).
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <string.h>

#include "../../src/split_bt_peripheral_vmk.c"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static int adv_start_calls;
static int adv_start_err;
static bool last_adv_low_duty;
static int adv_stop_calls;
static int status_events;
static bool last_status_connected;
static bt_addr_le_t bonded_central = {1, {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF}};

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
    return 0;
}
bt_security_t bt_conn_get_security(const struct bt_conn *conn) {
    ARG_UNUSED(conn);
    return BT_SECURITY_L2;
}
void bt_conn_unref(struct bt_conn *conn) { ARG_UNUSED(conn); }
int bt_conn_disconnect(struct bt_conn *conn, uint8_t reason) {
    ARG_UNUSED(conn);
    ARG_UNUSED(reason);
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
    ARG_UNUSED(conn);
    return 0;
}
int bt_le_scan_start(const struct bt_le_scan_param *param, bt_le_scan_cb_t cb) {
    ARG_UNUSED(param);
    ARG_UNUSED(cb);
    return 0;
}
int bt_le_scan_stop(void) { return 0; }
int bt_le_adv_start(const struct bt_le_adv_param *param, const struct bt_data *ad, size_t ad_len,
                    const struct bt_data *sd, size_t sd_len) {
    ARG_UNUSED(ad);
    ARG_UNUSED(ad_len);
    ARG_UNUSED(sd);
    ARG_UNUSED(sd_len);
    adv_start_calls++;
    last_adv_low_duty = param->low_duty;
    return adv_start_err;
}
int bt_le_adv_stop(void) {
    adv_stop_calls++;
    return 0;
}
void bt_foreach_bond(uint8_t id, void (*func)(const struct bt_bond_info *info, void *user_data),
                     void *user_data) {
    ARG_UNUSED(id);
    struct bt_bond_info info = {.addr = bonded_central};
    func(&info, user_data);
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
    return 0;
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
    ARG_UNUSED(source);
    ARG_UNUSED(ev);
    return 0;
}
int raise_zmk_split_peripheral_status_changed(struct zmk_split_peripheral_status_changed ev) {
    status_events++;
    last_status_connected = ev.connected;
    return 0;
}
int zmk_split_transport_peripheral_bt_report_event(
    const struct zmk_split_transport_peripheral_event *ev) {
    ARG_UNUSED(ev);
    return 0;
}

static void reset_state(void) {
    is_connected = false;
    is_bonded = false;
    low_duty_advertising = false;
    enabled = true;
    adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
    advertising_work.pending = false;
    advertising_work.delay_ms = 0;
    adv_start_calls = 0;
    adv_start_err = 0;
    last_adv_low_duty = false;
    adv_stop_calls = 0;
    status_events = 0;
    last_status_connected = false;
}

static void test_disconnect_retries_advertising_after_enomem_and_einval(void) {
    reset_state();
    struct bt_conn conn = {.role = BT_CONN_ROLE_PERIPHERAL, .dst = bonded_central};
    is_connected = true;

    disconnected(&conn, 0x08);
    CHECK(!is_connected);
    CHECK(advertising_work.pending);
    CHECK(advertising_work.delay_ms == VMK_ADV_DISCONNECT_DELAY_MS);

    /* Simulate bt_conn slot still busy (-ENOMEM) then peer still tearing down (-EINVAL). */
    adv_start_err = -ENOMEM;
    run_delayable(&advertising_work);
    CHECK(adv_start_calls == 1);
    CHECK(!last_adv_low_duty);
    CHECK(advertising_work.pending);
    CHECK(advertising_work.delay_ms == VMK_ADV_RETRY_INITIAL_MS);

    adv_start_err = -EINVAL;
    run_delayable(&advertising_work);
    CHECK(adv_start_calls == 2);
    CHECK(advertising_work.pending);
    CHECK(advertising_work.delay_ms == VMK_ADV_RETRY_INITIAL_MS * 2U);

    /* Teardown completes -> advertising succeeds and backoff resets. */
    adv_start_err = 0;
    run_delayable(&advertising_work);
    CHECK(adv_start_calls == 3);
    CHECK(!advertising_work.pending);
    CHECK(adv_retry_delay_ms == VMK_ADV_RETRY_INITIAL_MS);
}

static void test_adv_timeout_switches_to_low_duty_and_retries_if_busy(void) {
    reset_state();
    struct bt_conn conn = {.role = BT_CONN_ROLE_PERIPHERAL, .dst = bonded_central};

    connected(&conn, BT_HCI_ERR_ADV_TIMEOUT);
    CHECK(!is_connected);
    CHECK(low_duty_advertising);
    CHECK(advertising_work.pending);
    CHECK(advertising_work.delay_ms == 0);

    adv_start_err = -EAGAIN;
    run_delayable(&advertising_work);
    CHECK(advertising_work.pending);
    CHECK(last_adv_low_duty);

    adv_start_err = 0;
    run_delayable(&advertising_work);
    CHECK(!advertising_work.pending);
    CHECK(last_adv_low_duty);
}

static void test_non_timeout_connect_error_restarts_advertising(void) {
    reset_state();
    struct bt_conn conn = {.role = BT_CONN_ROLE_PERIPHERAL, .dst = bonded_central};

    /* BT_HCI_ERR_CONN_FAIL_TO_ESTAB (0x3e) used to halt advertising permanently. */
    connected(&conn, BT_HCI_ERR_CONN_FAIL_TO_ESTAB);
    CHECK(!is_connected);
    CHECK(!low_duty_advertising);
    CHECK(advertising_work.pending);
    CHECK(advertising_work.delay_ms == VMK_ADV_RETRY_INITIAL_MS);

    run_delayable(&advertising_work);
    CHECK(adv_start_calls == 1);
    CHECK(!advertising_work.pending);
}

static void test_connect_and_disable_cancel_pending_retry(void) {
    reset_state();
    struct bt_conn conn = {.role = BT_CONN_ROLE_PERIPHERAL, .dst = bonded_central};

    adv_start_err = -ENOMEM;
    split_peripheral_bt_set_enabled(true);
    run_delayable(&advertising_work);
    CHECK(advertising_work.pending);

    connected(&conn, 0);
    CHECK(is_connected);
    CHECK(!advertising_work.pending);

    disconnected(&conn, 0x13);
    CHECK(advertising_work.pending);
    split_peripheral_bt_set_enabled(false);
    CHECK(!advertising_work.pending);
    CHECK(adv_stop_calls == 1);
}

int main(void) {
    test_disconnect_retries_advertising_after_enomem_and_einval();
    test_adv_timeout_switches_to_low_duty_and_retries_if_busy();
    test_non_timeout_connect_error_restarts_advertising();
    test_connect_and_disable_cancel_pending_retry();

    if (failures != 0) {
        fprintf(stderr, "%d split peripheral reconnect check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split BLE peripheral reconnect hardening (4 cases)\n");
    return 0;
}

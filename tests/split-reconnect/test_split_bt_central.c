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
static int gatt_subscribe_calls;
static int gatt_subscribe_err;
static struct bt_gatt_subscribe_params *last_subscribe_params;
static int gatt_read_calls;
static bt_security_t conn_security_level;
static int set_security_calls;
static bt_security_t last_requested_security;
static int set_security_err;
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
    return conn_security_level;
}
int bt_conn_set_security(struct bt_conn *conn, bt_security_t sec) {
    ARG_UNUSED(conn);
    set_security_calls++;
    last_requested_security = sec;
    return set_security_err;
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
    gatt_subscribe_calls++;
    last_subscribe_params = params;
    return gatt_subscribe_err;
}
int bt_gatt_read(struct bt_conn *conn, struct bt_gatt_read_params *params) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);
    gatt_read_calls++;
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
    gatt_subscribe_calls = 0;
    gatt_subscribe_err = 0;
    last_subscribe_params = NULL;
    gatt_read_calls = 0;
    conn_security_level = BT_SECURITY_L2;
    set_security_calls = 0;
    last_requested_security = 0;
    set_security_err = 0;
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

static void feed_bas_pos_and_input_chrcs(struct bt_conn *conn) {
    struct peripheral_slot *slot = &peripherals[0];
    slot->discover_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
    slot->discover_params.end_handle = 0xffff;

    /* 1. Battery Service (BAS) appears before split_svc in toucan_right. */
    struct bt_gatt_chrc bas_chrc = {.uuid = BT_UUID_BAS_BATTERY_LEVEL, .value_handle = 11};
    struct bt_gatt_attr bas_attr = {.handle = 10, .user_data = &bas_chrc};
    (void)split_central_chrc_discovery_func(conn, &bas_attr, &slot->discover_params);

    /* 2. Split position_state characteristic. */
    struct bt_uuid_128 pos_uuid = BT_UUID_INIT_128(ZMK_SPLIT_BT_CHAR_POSITION_STATE_UUID);
    struct bt_gatt_chrc pos_chrc = {.uuid = &pos_uuid.uuid, .value_handle = 21};
    struct bt_gatt_attr pos_attr = {.handle = 20, .user_data = &pos_chrc};
    (void)split_central_chrc_discovery_func(conn, &pos_attr, &slot->discover_params);

    /* 3. Split input_event characteristic (trackpad_split@0, reg = 0) + CCC + CPF. */
    struct bt_uuid_128 in_uuid = BT_UUID_INIT_128(ZMK_SPLIT_BT_INPUT_EVENT_UUID);
    struct bt_gatt_chrc in_chrc = {.uuid = &in_uuid.uuid, .value_handle = 31};
    struct bt_gatt_attr in_attr = {.handle = 30, .user_data = &in_chrc};
    (void)split_central_chrc_discovery_func(conn, &in_attr, &slot->discover_params);

    if (slot->discover_params.type == BT_GATT_DISCOVER_STD_CHAR_DESC &&
        slot->discover_params.uuid == BT_UUID_GATT_CCC) {
        struct bt_gatt_attr ccc_attr = {.handle = 32, .user_data = (void *)1};
        (void)split_central_chrc_discovery_func(conn, &ccc_attr, &slot->discover_params);
    }

    if (slot->discover_params.type == BT_GATT_DISCOVER_STD_CHAR_DESC &&
        slot->discover_params.uuid == BT_UUID_GATT_CPF) {
        struct bt_gatt_cpf cpf = {.description = 0}; /* trackpad_split@0 has reg = 0 */
        struct bt_gatt_attr cpf_attr = {.handle = 33, .user_data = &cpf};
        (void)split_central_chrc_discovery_func(conn, &cpf_attr, &slot->discover_params);
    }
}

static void test_connect_requests_l2_security_and_tracks_confirmed_subscriptions(void) {
    reset_state();
    conn_security_level = BT_SECURITY_L1;
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    /* At L1, connect requests L2 and arms the watchdog without starting GATT discovery. */
    split_central_connected(&right_conn, 0);
    CHECK(set_security_calls == 1);
    CHECK(last_requested_security == BT_SECURITY_L2);
    CHECK(gatt_discover_calls == 0);
    CHECK(!peripherals[0].gatt_discovery_started);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_SUBSCRIBE_CHECK_DELAY_MS);
    CHECK(!peripheral_slot_subscriptions_ready(&peripherals[0]));

    /* Once security reaches L2, discovery is scheduled immediately (0 ms delay). */
    conn_security_level = BT_SECURITY_L2;
    split_central_security_changed(&right_conn, BT_SECURITY_L2, BT_SECURITY_ERR_SUCCESS);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == 0);

    run_delayable(&discover_retry_work);
    CHECK(gatt_discover_calls == 1);
    CHECK(peripherals[0].gatt_discovery_started);

    feed_bas_pos_and_input_chrcs(&right_conn);
    /* BAS and position_state must not alias the same disc_params struct. */
    CHECK(peripherals[0].batt_lvl_subscribe_params.disc_params !=
          peripherals[0].subscribe_params.disc_params);
    /* Both VOLATILE and NO_RESUB bits must be set so reconnect writes CCC. */
    CHECK(atomic_test_bit(peripherals[0].subscribe_params.flags, BT_GATT_SUBSCRIBE_FLAG_VOLATILE));
    CHECK(atomic_test_bit(peripherals[0].subscribe_params.flags, BT_GATT_SUBSCRIBE_FLAG_NO_RESUB));
    CHECK(atomic_test_bit(peripheral_input_slots[0].sub.flags, BT_GATT_SUBSCRIBE_FLAG_VOLATILE));
    CHECK(atomic_test_bit(peripheral_input_slots[0].sub.flags, BT_GATT_SUBSCRIBE_FLAG_NO_RESUB));
    /* reg = 0 trackpad slot must no longer be treated as pending after CPF. */
    CHECK(peripheral_input_slots[0].reg_valid);
    CHECK(!input_slot_is_pending(0));
    /* Watchdog stays armed until both CCC write callbacks confirm err == 0. */
    CHECK(discover_retry_work.pending);
    CHECK(peripherals[0].subscribe_params.subscribe != NULL);
    CHECK(peripheral_input_slots[0].sub.subscribe != NULL);

    peripherals[0].subscribe_params.subscribe(&right_conn, 0, &peripherals[0].subscribe_params);
    CHECK(peripherals[0].pos_subscribed);
    CHECK(!peripheral_slot_subscriptions_ready(&peripherals[0]));
    CHECK(discover_retry_work.pending);

    peripheral_input_slots[0].sub.subscribe(&right_conn, 0, &peripheral_input_slots[0].sub);
    CHECK(peripheral_input_slots[0].subscribed);
    CHECK(peripheral_slot_subscriptions_ready(&peripherals[0]));
    CHECK(!discover_retry_work.pending);
    CHECK(disconnect_calls == 0);
}

static void test_bas_read_succeeds_but_pos_ccc_fails_retries_and_disconnects(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    split_central_connected(&right_conn, 0);
    feed_bas_pos_and_input_chrcs(&right_conn);
    /* BAS read succeeded (monitor shows R battery), but position_state CCC write fails. */
    CHECK(gatt_read_calls == 1);
    peripherals[0].subscribe_params.subscribe(&right_conn, 0x05 /* BT_ATT_ERR_AUTHENTICATION */,
                                              &peripherals[0].subscribe_params);
    CHECK(!peripherals[0].pos_subscribed);
    CHECK(peripherals[0].subscribe_params.value_handle == 0);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_DISCOVER_RETRY_DELAY_MS);

    /* Exhaust bounded retries without ever confirming subscriptions -> must disconnect. */
    for (unsigned i = 0; i < VMK_DISCOVER_RETRY_MAX; i++) {
        run_delayable(&discover_retry_work);
        CHECK(disconnect_calls == 0);
        CHECK(discover_retry_work.pending);
    }
    run_delayable(&discover_retry_work);
    CHECK(disconnect_calls == 1);
    CHECK(last_disconnected == &right_conn);
}

static void test_watchdog_recovers_missing_input_subscription_without_resubscribing_pos(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    split_central_connected(&right_conn, 0);
    feed_bas_pos_and_input_chrcs(&right_conn);
    /* Keys confirm, trackpad CCC fails. */
    peripherals[0].subscribe_params.subscribe(&right_conn, 0, &peripherals[0].subscribe_params);
    peripheral_input_slots[0].sub.subscribe(&right_conn, 0x0e, &peripheral_input_slots[0].sub);
    CHECK(peripherals[0].pos_subscribed);
    CHECK(!peripheral_input_slots[0].subscribed);
    CHECK(discover_retry_work.pending);

    int subs_before_retry = gatt_subscribe_calls;
    run_delayable(&discover_retry_work);
    CHECK(gatt_discover_calls == 2);
    /* Re-discovery skips already-confirmed BAS and position_state, only resubscribes input. */
    feed_bas_pos_and_input_chrcs(&right_conn);
    CHECK(gatt_subscribe_calls == subs_before_retry + 1);
    peripheral_input_slots[0].sub.subscribe(&right_conn, 0, &peripheral_input_slots[0].sub);
    CHECK(peripheral_slot_subscriptions_ready(&peripherals[0]));
    CHECK(!discover_retry_work.pending);
    CHECK(disconnect_calls == 0);
}

static void test_security_changed_triggers_retry_when_not_ready(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTED;
    peripherals[0].conn = &right_conn;
    peripherals[0].discover_in_flight = false;
    peripherals[0].gatt_discovery_started = false;

    /* Auth error schedules 100 ms recovery retry. */
    split_central_security_changed(&right_conn, BT_SECURITY_L1, BT_SECURITY_ERR_AUTH_FAIL);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_DISCOVER_RETRY_DELAY_MS);

    /* L2 elevation before initial discovery started schedules immediate (0 ms) discovery
     * without burning a retry slot. */
    peripherals[0].discover_in_flight = true;
    peripherals[0].discover_retries = 2;
    discover_retry_work.pending = false;
    discover_retry_work.delay_ms = VMK_SUBSCRIBE_CHECK_DELAY_MS;
    split_central_security_changed(&right_conn, BT_SECURITY_L2, BT_SECURITY_ERR_SUCCESS);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == 0);
    CHECK(!peripherals[0].discover_in_flight);
    CHECK(peripherals[0].discover_retries == 0);

    /* L2 elevation after discovery started while idle triggers 100 ms retry. */
    peripherals[0].gatt_discovery_started = true;
    peripherals[0].discover_in_flight = false;
    discover_retry_work.pending = false;
    split_central_security_changed(&right_conn, BT_SECURITY_L2, BT_SECURITY_ERR_SUCCESS);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_DISCOVER_RETRY_DELAY_MS);

    /* L2 elevation while discovery is already in flight preserves the 1500 ms watchdog. */
    peripherals[0].discover_in_flight = true;
    discover_retry_work.delay_ms = VMK_SUBSCRIBE_CHECK_DELAY_MS;
    split_central_security_changed(&right_conn, BT_SECURITY_L2, BT_SECURITY_ERR_SUCCESS);
    CHECK(discover_retry_work.delay_ms == VMK_SUBSCRIBE_CHECK_DELAY_MS);
}

static void test_pending_subscriptions_survive_sibling_retry_without_mutation(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    split_central_connected(&right_conn, 0);
    feed_bas_pos_and_input_chrcs(&right_conn);
    CHECK(peripherals[0].pos_subscribe_pending);
    CHECK(peripheral_input_slots[0].subscribe_pending);

    /* Case A: input CCC fails while position CCC is still pending.
     * Recovery must NOT clear position subscribe_params and must only re-subscribe input. */
    uint16_t orig_pos_handle = peripherals[0].subscribe_params.value_handle;
    peripheral_input_slots[0].sub.subscribe(&right_conn, 0x05, &peripheral_input_slots[0].sub);
    CHECK(!peripheral_input_slots[0].subscribe_pending);
    CHECK(peripheral_input_slots[0].conn == NULL);
    CHECK(peripherals[0].pos_subscribe_pending);
    CHECK(discover_retry_work.pending);

    int subs_before = gatt_subscribe_calls;
    run_delayable(&discover_retry_work);
    CHECK(gatt_discover_calls == 2);
    /* Pending position subscribe params remained intact across recovery. */
    CHECK(peripherals[0].pos_subscribe_pending);
    CHECK(peripherals[0].subscribe_params.value_handle == orig_pos_handle);
    feed_bas_pos_and_input_chrcs(&right_conn);
    /* Only input was re-subscribed; pending position subscription was not re-issued. */
    CHECK(gatt_subscribe_calls == subs_before + 1);
    CHECK(peripheral_input_slots[0].subscribe_pending);

    /* Case B: position CCC fails while new input CCC is still pending.
     * Recovery must NOT release the pending input slot and must only re-subscribe position. */
    uint16_t orig_in_handle = peripheral_input_slots[0].sub.value_handle;
    uint16_t orig_in_ccc = peripheral_input_slots[0].sub.ccc_handle;
    peripherals[0].subscribe_params.subscribe(&right_conn, 0x05, &peripherals[0].subscribe_params);
    CHECK(!peripherals[0].pos_subscribe_pending);
    CHECK(peripheral_input_slots[0].subscribe_pending);

    subs_before = gatt_subscribe_calls;
    run_delayable(&discover_retry_work);
    CHECK(gatt_discover_calls == 3);
    /* Pending input slot remained owned and untouched across recovery. */
    CHECK(peripheral_input_slots[0].conn == &right_conn);
    CHECK(peripheral_input_slots[0].subscribe_pending);
    CHECK(peripheral_input_slots[0].sub.value_handle == orig_in_handle);
    CHECK(peripheral_input_slots[0].sub.ccc_handle == orig_in_ccc);
    feed_bas_pos_and_input_chrcs(&right_conn);
    CHECK(gatt_subscribe_calls == subs_before + 1);
    CHECK(peripherals[0].pos_subscribe_pending);

    /* Late callbacks confirm both subscriptions cleanly. */
    peripheral_input_slots[0].sub.subscribe(&right_conn, 0, &peripheral_input_slots[0].sub);
    peripherals[0].subscribe_params.subscribe(&right_conn, 0, &peripherals[0].subscribe_params);
    CHECK(!peripherals[0].pos_subscribe_pending);
    CHECK(!peripheral_input_slots[0].subscribe_pending);
    CHECK(peripheral_slot_subscriptions_ready(&peripherals[0]));
    CHECK(!discover_retry_work.pending);
    CHECK(disconnect_calls == 0);
}

static void test_stalled_pending_subscriptions_wait_without_rediscovery_then_disconnect(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    split_central_connected(&right_conn, 0);
    feed_bas_pos_and_input_chrcs(&right_conn);
    CHECK(gatt_discover_calls == 1);
    CHECK(peripherals[0].pos_subscribe_pending);
    CHECK(peripheral_input_slots[0].subscribe_pending);

    /* Both CCC writes stall indefinitely: watchdog must not mutate params or spam
     * bt_gatt_discover, and must disconnect once VMK_DISCOVER_RETRY_MAX expires. */
    for (unsigned i = 0; i < VMK_DISCOVER_RETRY_MAX; i++) {
        run_delayable(&discover_retry_work);
        CHECK(gatt_discover_calls == 1);
        CHECK(peripherals[0].pos_subscribe_pending);
        CHECK(peripheral_input_slots[0].subscribe_pending);
        CHECK(disconnect_calls == 0);
        CHECK(discover_retry_work.pending);
    }
    run_delayable(&discover_retry_work);
    CHECK(disconnect_calls == 1);
    CHECK(last_disconnected == &right_conn);
}

static void test_l1_security_stall_retries_without_discovery_then_disconnects(void) {
    reset_state();
    conn_security_level = BT_SECURITY_L1;
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    split_central_connected(&right_conn, 0);
    CHECK(set_security_calls == 1);
    CHECK(last_requested_security == BT_SECURITY_L2);
    CHECK(gatt_discover_calls == 0);
    CHECK(!peripherals[0].gatt_discovery_started);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_SUBSCRIBE_CHECK_DELAY_MS);

    /* Link stays stuck at L1: watchdog retries L2 without starting GATT discovery,
     * then disconnects once VMK_DISCOVER_RETRY_MAX expires. */
    for (unsigned i = 0; i < VMK_DISCOVER_RETRY_MAX; i++) {
        run_delayable(&discover_retry_work);
        CHECK(gatt_discover_calls == 0);
        CHECK(!peripherals[0].gatt_discovery_started);
        CHECK(set_security_calls == (int)(i + 2U));
        CHECK(disconnect_calls == 0);
        CHECK(discover_retry_work.pending);
        CHECK(discover_retry_work.delay_ms == VMK_SUBSCRIBE_CHECK_DELAY_MS);
    }

    run_delayable(&discover_retry_work);
    CHECK(gatt_discover_calls == 0);
    CHECK(disconnect_calls == 1);
    CHECK(last_disconnected == &right_conn);
    CHECK(!discover_retry_work.pending);
}

static void test_chrc_discovery_end_with_missing_subs_schedules_fast_retry(void) {
    reset_state();
    struct bt_conn right_conn = {.role = BT_CONN_ROLE_CENTRAL, .ref = 1};
    peripherals[0].state = PERIPHERAL_SLOT_STATE_CONNECTING;
    peripherals[0].conn = &right_conn;

    split_central_connected(&right_conn, 0);
    CHECK(gatt_discover_calls == 1);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_SUBSCRIBE_CHECK_DELAY_MS);
    CHECK(peripherals[0].discover_in_flight);

    /* Discovery terminates (!attr) with missing subscriptions: schedule fast 100 ms retry
     * while preserving discover_in_flight for bounded retry counting. */
    (void)split_central_chrc_discovery_func(&right_conn, NULL, &peripherals[0].discover_params);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_DISCOVER_RETRY_DELAY_MS);
    CHECK(peripherals[0].discover_in_flight);

    /* When all required subscriptions are pending (none missing), !attr preserves the
     * 1500 ms watchdog rather than triggering an immediate re-discovery. */
    feed_bas_pos_and_input_chrcs(&right_conn);
    CHECK(!peripheral_slot_has_missing_subscriptions(&peripherals[0]));
    discover_retry_work.pending = true;
    discover_retry_work.delay_ms = VMK_SUBSCRIBE_CHECK_DELAY_MS;
    (void)split_central_chrc_discovery_func(&right_conn, NULL, &peripherals[0].discover_params);
    CHECK(discover_retry_work.pending);
    CHECK(discover_retry_work.delay_ms == VMK_SUBSCRIBE_CHECK_DELAY_MS);
}

int main(void) {
    test_host_disconnect_does_not_emit_oob_battery_event();
    test_scan_start_failure_retries_and_omits_duplicate_filter();
    test_eir_found_stop_scan_failure_releases_slot_and_retries();
    test_gatt_discover_failure_retries_then_disconnects_on_exhaustion();
    test_connect_requests_l2_security_and_tracks_confirmed_subscriptions();
    test_bas_read_succeeds_but_pos_ccc_fails_retries_and_disconnects();
    test_watchdog_recovers_missing_input_subscription_without_resubscribing_pos();
    test_security_changed_triggers_retry_when_not_ready();
    test_pending_subscriptions_survive_sibling_retry_without_mutation();
    test_stalled_pending_subscriptions_wait_without_rediscovery_then_disconnect();
    test_l1_security_stall_retries_without_discovery_then_disconnects();
    test_chrc_discovery_end_with_missing_subs_schedules_fast_retry();

    if (failures != 0) {
        fprintf(stderr, "%d split central reconnect check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split BLE central reconnect hardening (12 cases)\n");
    return 0;
}

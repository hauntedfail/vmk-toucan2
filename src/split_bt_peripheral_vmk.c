/*
 * Copyright (c) 2022 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * VMK Toucan 2: replaces ZMK v0.3.0 app/src/split/bluetooth/peripheral.c at
 * build time (see CMakeLists.txt, pinned by upstream SHA-256).
 *
 * Fixes three sleep/disconnect reconnect wedges on split peripherals:
 *  1. Delayable advertising with bounded retry backoff so transient
 *     bt_le_adv_start() failures (-ENOMEM/-EINVAL while the old bt_conn
 *     reference is still unwinding) never permanently halt advertising.
 *  2. Resume advertising on any non-zero connected() error (such as
 *     BT_HCI_ERR_CONN_FAIL_TO_ESTAB), not only BT_HCI_ERR_ADV_TIMEOUT.
 *  3. Cancel pending advertising retries when connected or disabled so
 *     stale work cannot race with active links or transport shutdown.
 */

#include <zephyr/device.h>
#include <zephyr/init.h>

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

#include <zephyr/settings/settings.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci_types.h>

#include "peripheral.h"
#include "service.h"

#if IS_ENABLED(CONFIG_SETTINGS)

#include <zephyr/settings/settings.h>

#endif

#include <zephyr/logging/log.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/event_manager.h>
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/ble.h>
#include <zmk/split/bluetooth/uuid.h>

static const struct bt_data zmk_ble_ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA_BYTES(BT_DATA_UUID16_SOME, 0x0f, 0x18 /* Battery Service */
                  ),
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, ZMK_SPLIT_BT_SERVICE_UUID)};

static bool is_connected = false;

static bool is_bonded = false;

static void each_bond(const struct bt_bond_info *info, void *user_data) {
    bt_addr_le_t *addr = (bt_addr_le_t *)user_data;

    if (bt_addr_le_cmp(&info->addr, BT_ADDR_LE_NONE) != 0) {
        bt_addr_le_copy(addr, &info->addr);
    }
}

static int start_advertising(bool low_duty) {
    bt_addr_le_t central_addr = bt_addr_le_none;

    bt_foreach_bond(BT_ID_DEFAULT, each_bond, &central_addr);

    if (bt_addr_le_cmp(&central_addr, BT_ADDR_LE_NONE) != 0) {
        is_bonded = true;
        struct bt_le_adv_param adv_param = low_duty ? *BT_LE_ADV_CONN_DIR_LOW_DUTY(&central_addr)
                                                    : *BT_LE_ADV_CONN_DIR(&central_addr);
        return bt_le_adv_start(&adv_param, NULL, 0, NULL, 0);
    } else {
        is_bonded = false;
        return bt_le_adv_start(BT_LE_ADV_CONN, zmk_ble_ad, ARRAY_SIZE(zmk_ble_ad), NULL, 0);
    }
};

static bool low_duty_advertising = false;
static bool enabled = false;

/* VMK: delayable advertising with bounded retry backoff so transient
 * bt_le_adv_start() errors (-ENOMEM/-EINVAL while the old bt_conn unwinds)
 * never silence the peripheral half permanently. */
#define VMK_ADV_DISCONNECT_DELAY_MS 20U
#define VMK_ADV_RETRY_INITIAL_MS 50U
#define VMK_ADV_RETRY_MAX_MS 500U

static uint32_t adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
static void advertising_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(advertising_work, advertising_cb);

static void advertising_cb(struct k_work *work) {
    ARG_UNUSED(work);

    if (!enabled || is_connected) {
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
        return;
    }

    const int err = start_advertising(low_duty_advertising);
    if (err == 0 || err == -EALREADY) {
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
        return;
    }

    LOG_WRN("Failed to start advertising (%d); retrying in %u ms", err, adv_retry_delay_ms);
    (void)k_work_reschedule(&advertising_work, K_MSEC(adv_retry_delay_ms));
    if (adv_retry_delay_ms < VMK_ADV_RETRY_MAX_MS) {
        const uint32_t next_delay = adv_retry_delay_ms * 2U;
        adv_retry_delay_ms = next_delay > VMK_ADV_RETRY_MAX_MS ? VMK_ADV_RETRY_MAX_MS : next_delay;
    }
}

static void connected(struct bt_conn *conn, uint8_t err) {
    is_connected = (err == 0);

    raise_zmk_split_peripheral_status_changed(
        (struct zmk_split_peripheral_status_changed){.connected = is_connected});

    if (err == 0) {
        (void)k_work_cancel_delayable(&advertising_work);
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
        return;
    }

    if (enabled) {
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
        if (err == BT_HCI_ERR_ADV_TIMEOUT) {
            low_duty_advertising = true;
            (void)k_work_reschedule(&advertising_work, K_NO_WAIT);
        } else {
            /* VMK: recover from non-timeout connection establishment failures
             * (e.g. BT_HCI_ERR_CONN_FAIL_TO_ESTAB) after one-shot directed adv. */
            LOG_WRN("Peripheral connection failed (0x%02x); restarting advertising", err);
            low_duty_advertising = false;
            (void)k_work_reschedule(&advertising_work, K_MSEC(VMK_ADV_RETRY_INITIAL_MS));
        }
    }
}

static void disconnected(struct bt_conn *conn, uint8_t reason) {
    char addr[BT_ADDR_LE_STR_LEN];

    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    LOG_DBG("Disconnected from %s (reason 0x%02x)", addr, reason);

    is_connected = false;

    raise_zmk_split_peripheral_status_changed(
        (struct zmk_split_peripheral_status_changed){.connected = is_connected});

    if (enabled) {
        low_duty_advertising = false;
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
        /* VMK: brief delay lets bt_rx release the disconnected bt_conn before
         * directed advertising allocates the next slot; advertising_cb retries
         * automatically if teardown is still in flight. */
        (void)k_work_reschedule(&advertising_work, K_MSEC(VMK_ADV_DISCONNECT_DELAY_MS));
    }
}

static void security_changed(struct bt_conn *conn, bt_security_t level, enum bt_security_err err) {
    char addr[BT_ADDR_LE_STR_LEN];

    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    if (!err) {
        LOG_DBG("Security changed: %s level %u", addr, level);
    } else {
        LOG_ERR("Security failed: %s level %u err %d", addr, level, err);
    }
}

static void le_param_updated(struct bt_conn *conn, uint16_t interval, uint16_t latency,
                             uint16_t timeout) {
    char addr[BT_ADDR_LE_STR_LEN];

    bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    LOG_DBG("%s: interval %d latency %d timeout %d", addr, interval, latency, timeout);
}

static struct bt_conn_cb conn_callbacks = {
    .connected = connected,
    .disconnected = disconnected,
    .security_changed = security_changed,
    .le_param_updated = le_param_updated,
};

static void auth_pairing_complete(struct bt_conn *conn, bool bonded) { is_bonded = bonded; }

static struct bt_conn_auth_info_cb zmk_peripheral_ble_auth_info_cb = {
    .pairing_complete = auth_pairing_complete,
};

bool zmk_split_bt_peripheral_is_connected(void) { return is_connected; }

bool zmk_split_bt_peripheral_is_bonded(void) { return is_bonded; }

static zmk_split_transport_peripheral_status_changed_cb_t transport_status_cb;

static int
split_peripheral_bt_set_status_callback(zmk_split_transport_peripheral_status_changed_cb_t cb) {
    transport_status_cb = cb;
    return 0;
}

static void find_first_conn(struct bt_conn *conn, void *data) {
    struct bt_conn **cp = (struct bt_conn **)data;

    *cp = conn;
}

static int split_peripheral_bt_set_enabled(bool en) {
    int err;

    enabled = en;
    if (en) {
        low_duty_advertising = false;
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;
        (void)k_work_reschedule(&advertising_work, K_NO_WAIT);
        return 0;
    } else {
        (void)k_work_cancel_delayable(&advertising_work);
        adv_retry_delay_ms = VMK_ADV_RETRY_INITIAL_MS;

        struct bt_conn *conn = NULL;
        bt_conn_foreach(BT_CONN_TYPE_LE, find_first_conn, &conn);
        if (conn) {
            err = bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
            if (err < 0) {
                LOG_WRN("Failed to disconnect connection to central (%d)", err);
            }
        }

        err = bt_le_adv_stop();

        if (err < 0) {
            LOG_WRN("Failed to stop advertising (%d)", err);
        }

        return 0;
    }
}

static void notify_transport_status(void);

static void notify_status_work_cb(struct k_work *_work) { notify_transport_status(); }

static K_WORK_DEFINE(notify_status_work, notify_status_work_cb);

static bool settings_loaded = false;

static struct zmk_split_transport_status split_peripheral_bt_get_status(void) {
    return (struct zmk_split_transport_status){
        .available = !IS_ENABLED(CONFIG_ZMK_BLE_CLEAR_BONDS_ON_START) && settings_loaded,
        .enabled = enabled,
        .connections = zmk_split_bt_peripheral_is_connected()
                           ? ZMK_SPLIT_TRANSPORT_CONNECTIONS_STATUS_ALL_CONNECTED
                           : ZMK_SPLIT_TRANSPORT_CONNECTIONS_STATUS_DISCONNECTED,
    };
}

static const struct zmk_split_transport_peripheral_api peripheral_api = {
    .report_event = zmk_split_transport_peripheral_bt_report_event,
    .set_enabled = split_peripheral_bt_set_enabled,
    .set_status_callback = split_peripheral_bt_set_status_callback,
    .get_status = split_peripheral_bt_get_status,
};

ZMK_SPLIT_TRANSPORT_PERIPHERAL_REGISTER(bt_peripheral, &peripheral_api,
                                        CONFIG_ZMK_SPLIT_BLE_PRIORITY);

struct zmk_split_transport_peripheral *zmk_split_transport_peripheral_bt(void) {
    return &bt_peripheral;
}

static void notify_transport_status(void) {
    if (transport_status_cb) {
        transport_status_cb(&bt_peripheral, split_peripheral_bt_get_status());
    }
}

static int zmk_peripheral_ble_complete_startup(void) {
#if IS_ENABLED(CONFIG_ZMK_BLE_CLEAR_BONDS_ON_START)
    LOG_WRN("Clearing all existing BLE bond information from the keyboard");

    bt_unpair(BT_ID_DEFAULT, NULL);
#else
    bt_conn_cb_register(&conn_callbacks);
    bt_conn_auth_info_cb_register(&zmk_peripheral_ble_auth_info_cb);

    low_duty_advertising = false;

    settings_loaded = true;
    k_work_submit(&notify_status_work);
#endif

    return 0;
}

#if IS_ENABLED(CONFIG_SETTINGS)

static int peripheral_ble_handle_set(const char *name, size_t len, settings_read_cb read_cb,
                                     void *cb_arg) {
    return 0;
}

static struct settings_handler ble_peripheral_settings_handler = {
    .name = "ble_peripheral",
    .h_set = peripheral_ble_handle_set,
    .h_commit = zmk_peripheral_ble_complete_startup};

#endif // IS_ENABLED(CONFIG_SETTINGS)

static int zmk_peripheral_ble_init(void) {
    int err = bt_enable(NULL);

    if (err) {
        LOG_ERR("BLUETOOTH FAILED (%d)", err);
        return err;
    }

#if IS_ENABLED(CONFIG_SETTINGS)
    settings_register(&ble_peripheral_settings_handler);
#else
    zmk_peripheral_ble_complete_startup();
#endif

    return 0;
}

SYS_INIT(zmk_peripheral_ble_init, APPLICATION, CONFIG_ZMK_BLE_INIT_PRIORITY);

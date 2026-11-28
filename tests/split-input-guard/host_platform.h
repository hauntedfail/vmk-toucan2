/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Minimal host ABI for testing src/split_input_guard.c directly on the host.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONFIG_ZMK_LOG_LEVEL 4
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define ARG_UNUSED(x) (void)(x)
#define BUILD_ASSERT(condition, ...) _Static_assert(condition, "" __VA_ARGS__)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_INF(...)
#define LOG_WRN(...) host_guard_warning()
#define LOG_ERR(...) host_guard_warning()
void host_guard_warning(void);

#define INPUT_EV_KEY 0x01
#define INPUT_EV_REL 0x02

struct k_spinlock {
    int held;
};
typedef int k_spinlock_key_t;
k_spinlock_key_t k_spin_lock(struct k_spinlock *lock);
void k_spin_unlock(struct k_spinlock *lock, k_spinlock_key_t key);

struct k_work {
    void (*handler)(struct k_work *work);
};
#define K_WORK_DEFINE(_name, _handler) struct k_work _name = {.handler = _handler}
int k_work_submit(struct k_work *work);

#define BT_CONN_ROLE_CENTRAL 0
#define BT_CONN_ROLE_PERIPHERAL 1

struct bt_conn {
    uint8_t role;
    int info_err;
};

struct bt_conn_info {
    uint8_t role;
};

struct bt_conn_cb {
    void (*disconnected)(struct bt_conn *conn, uint8_t reason);
};

int bt_conn_get_info(const struct bt_conn *conn, struct bt_conn_info *info);

#define BT_CONN_CB_DEFINE(_name) static struct bt_conn_cb _name

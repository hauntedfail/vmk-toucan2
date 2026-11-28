/*
 * Host tests for the central-side peripheral disconnect input guard
 * (src/split_input_guard_state.c and src/split_input_guard.c, compiled for real).
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <string.h>

#include "../../src/split_input_guard.c"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define BTN_0 0x110
#define BTN_1 0x111
#define BTN_TOUCH 0x14a
#define REL_X 0x00

struct reported_event {
    uint8_t reg;
    uint8_t type;
    uint16_t code;
    int32_t value;
    bool sync;
};

static struct reported_event reported[64];
static int reported_count;
static struct k_work *submitted_work;
static int submit_count;
static int warnings;
static int lock_misuse;

void host_guard_warning(void) { warnings++; }

k_spinlock_key_t k_spin_lock(struct k_spinlock *lock) {
    if (lock->held != 0) {
        lock_misuse++;
    }
    lock->held = 1;
    return 3;
}

void k_spin_unlock(struct k_spinlock *lock, k_spinlock_key_t key) {
    if (lock->held != 1 || key != 3) {
        lock_misuse++;
    }
    lock->held = 0;
}

int k_work_submit(struct k_work *work) {
    submit_count++;
    submitted_work = work;
    return 1;
}

int bt_conn_get_info(const struct bt_conn *conn, struct bt_conn_info *info) {
    if (conn->info_err != 0) {
        return conn->info_err;
    }
    info->role = conn->role;
    return 0;
}

int __real_zmk_input_split_report_peripheral_event(uint8_t reg, uint8_t type, uint16_t code,
                                                   int32_t value, bool sync) {
    if (reported_count < (int)ARRAY_SIZE(reported)) {
        reported[reported_count] = (struct reported_event){
            .reg = reg, .type = type, .code = code, .value = value, .sync = sync};
    }
    reported_count++;
    return 0;
}

static void reset(void) {
    split_input_guard_init(&guard_state);
    memset(reported, 0, sizeof(reported));
    reported_count = 0;
    submitted_work = NULL;
    submit_count = 0;
    warnings = 0;
    lock_misuse = 0;
}

static void run_work(void) {
    struct k_work *work = submitted_work;
    if (work == NULL) {
        return;
    }
    submitted_work = NULL;
    work->handler(work);
}

static void test_disconnect_releases_held_touch_and_buttons(void) {
    reset();
    CHECK(__wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_TOUCH, 1, true) == 0);
    CHECK(__wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_0, 1, true) == 0);
    CHECK(__wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_REL, REL_X, 12, true) == 0);
    CHECK(split_input_guard_held_count(&guard_state) == 2);
    CHECK(reported_count == 3);

    struct bt_conn peripheral_conn = {.role = BT_CONN_ROLE_CENTRAL, .info_err = 0};
    vmk_split_input_guard_cb.disconnected(&peripheral_conn, 0x08);
    CHECK(submit_count == 1);
    run_work();

    CHECK(split_input_guard_held_count(&guard_state) == 0);
    CHECK(warnings == 1);
    CHECK(reported_count == 5);
    CHECK(reported[3].reg == 0 && reported[3].type == INPUT_EV_KEY && reported[3].code == BTN_TOUCH &&
          reported[3].value == 0 && reported[3].sync);
    CHECK(reported[4].reg == 0 && reported[4].type == INPUT_EV_KEY && reported[4].code == BTN_0 &&
          reported[4].value == 0 && reported[4].sync);
    CHECK(lock_misuse == 0);
}

static void test_host_ble_disconnect_is_ignored(void) {
    reset();
    __wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_TOUCH, 1, true);
    CHECK(split_input_guard_held_count(&guard_state) == 1);

    /* Host BLE link has GAP role PERIPHERAL on the central half. */
    struct bt_conn host_conn = {.role = BT_CONN_ROLE_PERIPHERAL, .info_err = 0};
    vmk_split_input_guard_cb.disconnected(&host_conn, 0x13);
    CHECK(submit_count == 0);
    CHECK(split_input_guard_held_count(&guard_state) == 1);
    CHECK(reported_count == 1);
}

static void test_normal_release_leaves_nothing_to_synthesize(void) {
    reset();
    __wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_TOUCH, 1, true);
    __wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_TOUCH, 0, true);
    CHECK(split_input_guard_held_count(&guard_state) == 0);

    struct bt_conn peripheral_conn = {.role = BT_CONN_ROLE_CENTRAL, .info_err = 0};
    vmk_split_input_guard_cb.disconnected(&peripheral_conn, 0x08);
    run_work();

    CHECK(reported_count == 2);
    CHECK(warnings == 0);
}

static void test_duplicate_press_and_capacity_limit(void) {
    reset();
    __wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_1, 1, true);
    __wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, BTN_1, 1, true);
    CHECK(split_input_guard_held_count(&guard_state) == 1);

    for (uint16_t i = 0; i < SPLIT_INPUT_GUARD_MAX_HELD + 4; i++) {
        __wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, (uint16_t)(0x200 + i), 1,
                                                       true);
    }
    CHECK(split_input_guard_held_count(&guard_state) == SPLIT_INPUT_GUARD_MAX_HELD);
    CHECK(guard_state.overflows == 5);
}

int main(void) {
    test_disconnect_releases_held_touch_and_buttons();
    test_host_ble_disconnect_is_ignored();
    test_normal_release_leaves_nothing_to_synthesize();
    test_duplicate_press_and_capacity_limit();

    if (failures != 0) {
        fprintf(stderr, "%d split-input-guard check(s) failed\n", failures);
        return 1;
    }

    printf("PASS: split peripheral disconnect input guard (4 cases)\n");
    return 0;
}

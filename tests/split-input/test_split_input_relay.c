/*
 * Host tests for the relay that sends trackpad events from the peripheral
 * half to the central half (src/split_input_relay.c, compiled for real).
 *
 * The defect it removes: ZMK v0.3.0 sends each trackpad event to the central
 * half from the thread that delivers input events. When the radio link stalls
 * that thread waits for a free transmit slot, the trackpad driver then blocks
 * the system work queue on the full input queue, and the system work queue is
 * the only place where transmit slots are freed. The peripheral half hangs.
 * So the property under test is: reporting an input event never enters the
 * transport in the caller's context, however long the link is stalled.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <string.h>

#include "../../src/split_input_relay.c"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define REL_X 0x00
#define REL_Y 0x01
#define REL_WHEEL 0x08
#define BTN_0 0x110
#define BTN_TOUCH 0x14a

/* ---- mocked platform ---------------------------------------------------- */

static struct zmk_split_transport_peripheral_event sent[64];
static int sent_count;
static int transport_result;
static bool relay_thread_running;
static int sent_outside_relay_thread;
static int warnings;

static struct k_work_q *started_queue;
static int started_priority;
static size_t started_stack_size;
static struct k_work_q *submitted_queue;
static struct k_work *submitted_work;
static int submit_count;
static int submit_result;

static int report_during_send;
static int lock_depth;
static int lock_misuse;
static int sent_with_lock_held;

void host_log_warning(void) { warnings++; }

k_spinlock_key_t k_spin_lock(struct k_spinlock *lock) {
    if (lock->held != 0) {
        lock_misuse++;
    }
    lock->held = 1;
    lock_depth++;
    return 7;
}

void k_spin_unlock(struct k_spinlock *lock, k_spinlock_key_t key) {
    if (lock->held != 1 || key != 7) {
        lock_misuse++;
    }
    lock->held = 0;
    lock_depth--;
}

void k_work_queue_start(struct k_work_q *queue, k_thread_stack_t *stack, size_t stack_size,
                        int priority, const struct k_work_queue_config *config) {
    queue->started = true;
    started_queue = queue;
    started_priority = priority;
    started_stack_size = stack_size;
}

int k_work_submit_to_queue(struct k_work_q *queue, struct k_work *work) {
    submit_count++;
    if (submit_result < 0) {
        return submit_result;
    }
    submitted_queue = queue;
    submitted_work = work;
    return 1;
}

/* The transport of the active split connection (Bluetooth on the Toucan2). */
int __real_zmk_split_peripheral_report_event(
    const struct zmk_split_transport_peripheral_event *event) {
    if (!relay_thread_running &&
        event->type == ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT) {
        sent_outside_relay_thread++;
    }
    if (lock_depth != 0) {
        sent_with_lock_held++;
    }
    if (sent_count < (int)ARRAY_SIZE(sent)) {
        sent[sent_count] = *event;
    }
    sent_count++;
    if (report_during_send > 0) {
        /* The input thread preempts the relay thread in the middle of a send. */
        const struct zmk_split_transport_peripheral_event next = {
            .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT,
            .data = {.input_event = {.reg = 0,
                                     .sync = 1,
                                     .type = INPUT_EV_KEY,
                                     .code = 0x200 + report_during_send,
                                     .value = 1}}};
        report_during_send--;
        relay_thread_running = false;
        __wrap_zmk_split_peripheral_report_event(&next);
        relay_thread_running = true;
    }
    return transport_result;
}

/* ---- fixture ------------------------------------------------------------ */

static void reset(void) {
    struct split_input_event discarded;
    while (split_input_queue_pop(&relay_queue, &discarded)) {
    }
    relay_queue.lost = 0;
    relay_loss_logged = false;
    memset(sent, 0, sizeof(sent));
    sent_count = 0;
    transport_result = 0;
    report_during_send = 0;
    relay_thread_running = false;
    sent_outside_relay_thread = 0;
    warnings = 0;
    submitted_queue = NULL;
    submitted_work = NULL;
    submit_count = 0;
    submit_result = 0;
    lock_misuse = 0;
    sent_with_lock_held = 0;
}

static int report_input(uint8_t type, uint16_t code, int32_t value, bool sync) {
    const struct zmk_split_transport_peripheral_event event = {
        .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT,
        .data = {.input_event = {.reg = 0,
                                 .sync = sync ? 1 : 0,
                                 .type = type,
                                 .code = code,
                                 .value = value}}};
    return __wrap_zmk_split_peripheral_report_event(&event);
}

/* What the relay's own thread does once the scheduler gets to it. */
static void run_relay_thread(void) {
    struct k_work *work = submitted_work;
    if (work == NULL) {
        return;
    }
    submitted_work = NULL;
    relay_thread_running = true;
    work->handler(work);
    relay_thread_running = false;
}

static bool sent_input_is(int index, uint8_t type, uint16_t code, int32_t value, bool sync) {
    const struct zmk_split_transport_peripheral_event *event = &sent[index];
    return index < sent_count &&
           event->type == ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT &&
           event->data.input_event.reg == 0 && event->data.input_event.type == type &&
           event->data.input_event.code == code && event->data.input_event.value == value &&
           event->data.input_event.sync == (sync ? 1 : 0);
}

/* ---- tests -------------------------------------------------------------- */

static void test_init_starts_the_relay_thread(void) {
    CHECK(host_sys_init() == 0);
    CHECK(started_queue == &relay_work_q);
    CHECK(relay_work_q.started);
    CHECK(started_priority == CONFIG_ZMK_SPLIT_BLE_PERIPHERAL_PRIORITY);
    CHECK(started_stack_size == CONFIG_TOUCAN_SPLIT_INPUT_RELAY_STACK_SIZE);
}

static void test_input_event_is_not_sent_in_the_callers_context(void) {
    reset();
    CHECK(report_input(INPUT_EV_KEY, BTN_TOUCH, 1, true) == 0);
    CHECK(sent_count == 0);
    CHECK(submit_count == 1);
    CHECK(submitted_queue == &relay_work_q);

    run_relay_thread();
    CHECK(sent_count == 1);
    CHECK(sent_input_is(0, INPUT_EV_KEY, BTN_TOUCH, 1, true));
    CHECK(sent_outside_relay_thread == 0);
    CHECK(sent_with_lock_held == 0);
    CHECK(lock_misuse == 0);
}

static void test_events_arrive_in_order_with_all_fields(void) {
    reset();
    const struct zmk_split_transport_peripheral_event event = {
        .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT,
        .data = {.input_event = {
                     .reg = 3, .sync = 1, .type = INPUT_EV_REL, .code = 0x1234, .value = -70000}}};
    report_input(INPUT_EV_KEY, BTN_0, 1, true);
    CHECK(__wrap_zmk_split_peripheral_report_event(&event) == 0);
    report_input(INPUT_EV_KEY, BTN_0, 0, true);
    run_relay_thread();

    CHECK(sent_count == 3);
    CHECK(sent_input_is(0, INPUT_EV_KEY, BTN_0, 1, true));
    CHECK(sent[1].type == ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT);
    CHECK(sent[1].data.input_event.reg == 3);
    CHECK(sent[1].data.input_event.sync == 1);
    CHECK(sent[1].data.input_event.type == INPUT_EV_REL);
    CHECK(sent[1].data.input_event.code == 0x1234);
    CHECK(sent[1].data.input_event.value == -70000);
    CHECK(sent_input_is(2, INPUT_EV_KEY, BTN_0, 0, true));
}

/*
 * The hang: the link is stalled (the relay thread does not get to send) while
 * two fingers keep scrolling, then lift. Every report must return at once,
 * and the release must reach the central half once the link is back.
 */
static void test_stalled_link_never_blocks_the_caller_and_keeps_the_release(void) {
    reset();
    CHECK(report_input(INPUT_EV_KEY, BTN_TOUCH, 1, true) == 0);
    for (int i = 0; i < 5000; i++) {
        CHECK(report_input(INPUT_EV_REL, REL_WHEEL, 2, true) == 0);
        CHECK(report_input(INPUT_EV_REL, REL_X, 1, false) == 0);
        CHECK(report_input(INPUT_EV_REL, REL_Y, -1, true) == 0);
    }
    CHECK(report_input(INPUT_EV_KEY, BTN_TOUCH, 0, true) == 0);
    CHECK(sent_count == 0);
    CHECK(warnings == 0);

    run_relay_thread();
    CHECK(sent_count == 5);
    CHECK(sent_input_is(0, INPUT_EV_KEY, BTN_TOUCH, 1, true));
    CHECK(sent_input_is(1, INPUT_EV_REL, REL_WHEEL, 10000, true));
    CHECK(sent_input_is(2, INPUT_EV_REL, REL_X, 5000, false));
    CHECK(sent_input_is(3, INPUT_EV_REL, REL_Y, -5000, true));
    CHECK(sent_input_is(4, INPUT_EV_KEY, BTN_TOUCH, 0, true));
    CHECK(sent_outside_relay_thread == 0);
    CHECK(sent_with_lock_held == 0);
    CHECK(lock_misuse == 0);
}

/* Events reported while the relay thread is in the middle of sending are
 * picked up by the same run or by the next one, never lost. */
static void test_event_reported_after_a_run_is_sent_by_the_next_run(void) {
    reset();
    report_input(INPUT_EV_KEY, BTN_0, 1, true);
    run_relay_thread();
    report_input(INPUT_EV_KEY, BTN_0, 0, true);
    CHECK(sent_count == 1);
    run_relay_thread();
    CHECK(sent_count == 2);
    CHECK(sent_input_is(1, INPUT_EV_KEY, BTN_0, 0, true));
}

/* An event reported while the relay thread is inside the transport goes out
 * in the same run, after the one being sent. */
static void test_event_reported_during_a_send_is_not_lost(void) {
    reset();
    report_during_send = 2;
    report_input(INPUT_EV_KEY, BTN_0, 1, true);
    run_relay_thread();
    CHECK(sent_count == 3);
    CHECK(sent_input_is(0, INPUT_EV_KEY, BTN_0, 1, true));
    CHECK(sent_input_is(1, INPUT_EV_KEY, 0x202, 1, true));
    CHECK(sent_input_is(2, INPUT_EV_KEY, 0x201, 1, true));
    CHECK(split_input_queue_len(&relay_queue) == 0);
    CHECK(sent_outside_relay_thread == 0);
    CHECK(sent_with_lock_held == 0);
    CHECK(lock_misuse == 0);
}

/* No connection: the transport refuses each event; the queue still drains. */
static void test_transport_error_does_not_stop_the_queue(void) {
    reset();
    transport_result = -ENOTCONN;
    report_input(INPUT_EV_KEY, BTN_TOUCH, 1, true);
    report_input(INPUT_EV_KEY, BTN_TOUCH, 0, true);
    run_relay_thread();
    CHECK(sent_count == 2);
    CHECK(split_input_queue_len(&relay_queue) == 0);

    transport_result = 0;
    report_input(INPUT_EV_KEY, BTN_0, 1, true);
    run_relay_thread();
    CHECK(sent_count == 3);
    CHECK(sent_input_is(2, INPUT_EV_KEY, BTN_0, 1, true));
}

/* Key positions, sensors and battery levels have their own path in ZMK. */
static void test_other_events_go_straight_to_the_transport(void) {
    reset();
    const struct zmk_split_transport_peripheral_event key = {
        .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_KEY_POSITION_EVENT,
        .data = {.key_position_event = {.position = 17, .pressed = 1}}};
    const struct zmk_split_transport_peripheral_event battery = {
        .type = ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_BATTERY_EVENT,
        .data = {.battery_event = {.level = 80}}};

    transport_result = -EIO;
    CHECK(__wrap_zmk_split_peripheral_report_event(&key) == -EIO);
    transport_result = 0;
    CHECK(__wrap_zmk_split_peripheral_report_event(&battery) == 0);

    CHECK(sent_count == 2);
    CHECK(sent[0].type == ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_KEY_POSITION_EVENT);
    CHECK(sent[0].data.key_position_event.position == 17);
    CHECK(sent[0].data.key_position_event.pressed == 1);
    CHECK(sent[1].type == ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_BATTERY_EVENT);
    CHECK(sent[1].data.battery_event.level == 80);
    CHECK(submit_count == 0);
    CHECK(split_input_queue_len(&relay_queue) == 0);
}

static void fill_queue_with_key_events(void) {
    for (int i = 0; i < CONFIG_TOUCAN_SPLIT_INPUT_RELAY_QUEUE_SIZE; i++) {
        CHECK(report_input(INPUT_EV_KEY, BTN_0, i % 2 == 0, true) == 0);
    }
}

/* A queue full of state changes is reported once per stall, not once per
 * lost event: a stalled link would otherwise flood the log. */
static void test_lost_events_are_logged_once_per_stall(void) {
    reset();
    fill_queue_with_key_events();
    CHECK(warnings == 0);
    CHECK(report_input(INPUT_EV_REL, REL_X, 1, true) == 0);
    CHECK(warnings == 1);
    CHECK(report_input(INPUT_EV_KEY, BTN_TOUCH, 0, true) == 0);
    CHECK(report_input(INPUT_EV_REL, REL_X, 1, true) == 0);
    CHECK(warnings == 1);
    CHECK(relay_queue.lost == 3);

    run_relay_thread();
    CHECK(sent_count == CONFIG_TOUCAN_SPLIT_INPUT_RELAY_QUEUE_SIZE);
    CHECK(sent_input_is(sent_count - 1, INPUT_EV_KEY, BTN_TOUCH, 0, true));

    /* The queue drained; the next stall is reported again. */
    fill_queue_with_key_events();
    CHECK(warnings == 1);
    CHECK(report_input(INPUT_EV_REL, REL_X, 1, true) == 0);
    CHECK(warnings == 2);
}

/* The event stays queued and goes out with the next one. */
static void test_failed_submit_is_reported_and_recovered(void) {
    reset();
    submit_result = -ENODEV;
    CHECK(report_input(INPUT_EV_KEY, BTN_TOUCH, 1, true) == -ENODEV);
    CHECK(warnings == 1);
    CHECK(split_input_queue_len(&relay_queue) == 1);

    submit_result = 0;
    CHECK(report_input(INPUT_EV_KEY, BTN_TOUCH, 0, true) == 0);
    run_relay_thread();
    CHECK(sent_count == 2);
    CHECK(sent_input_is(0, INPUT_EV_KEY, BTN_TOUCH, 1, true));
    CHECK(sent_input_is(1, INPUT_EV_KEY, BTN_TOUCH, 0, true));
}

static void test_zero_rel_filter_cuts_redundant_axis_sends(void) {
    reset();
    /* relay_init() enables drop_zero_rel when CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL=1. */
    CHECK(relay_queue.drop_zero_rel);
    CHECK(report_input(INPUT_EV_REL, REL_X, 7, false) == 0);
    CHECK(report_input(INPUT_EV_REL, REL_Y, 0, true) == 0);
    CHECK(submit_count == 1);
    run_relay_thread();
    CHECK(sent_count == 1);
    CHECK(sent_input_is(0, INPUT_EV_REL, REL_X, 7, true));
}

int main(void) {
    test_init_starts_the_relay_thread();
    test_input_event_is_not_sent_in_the_callers_context();
    test_events_arrive_in_order_with_all_fields();
    test_stalled_link_never_blocks_the_caller_and_keeps_the_release();
    test_event_reported_after_a_run_is_sent_by_the_next_run();
    test_event_reported_during_a_send_is_not_lost();
    test_transport_error_does_not_stop_the_queue();
    test_other_events_go_straight_to_the_transport();
    test_lost_events_are_logged_once_per_stall();
    test_failed_submit_is_reported_and_recovered();
    test_zero_rel_filter_cuts_redundant_axis_sends();

    if (failures != 0) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split input relay (11 cases)\n");
    return 0;
}

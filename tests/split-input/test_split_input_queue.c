/*
 * Host tests for the queue of trackpad events on the peripheral half
 * (src/split_input_queue.c, compiled for real).
 *
 * SPDX-License-Identifier: MIT
 */

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "split_input_queue.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define EV_KEY 0x01
#define EV_REL SPLIT_INPUT_TYPE_REL
#define EV_ABS 0x03
#define REL_X 0x00
#define REL_Y 0x01
#define REL_WHEEL 0x08
#define BTN_0 0x110
#define BTN_TOUCH 0x14a

#define CAPACITY 8

static struct split_input_event slots[CAPACITY];
static struct split_input_queue queue;

static void reset(void) {
    memset(slots, 0xA5, sizeof(slots));
    split_input_queue_init(&queue, slots, CAPACITY);
}

static struct split_input_event ev(uint8_t type, uint16_t code, int32_t value, bool sync) {
    return (struct split_input_event){
        .reg = 0, .sync = sync ? 1 : 0, .type = type, .code = code, .value = value};
}

static enum split_input_push_result push(uint8_t type, uint16_t code, int32_t value, bool sync) {
    const struct split_input_event event = ev(type, code, value, sync);
    return split_input_queue_push(&queue, &event);
}

static bool pop_is(uint8_t type, uint16_t code, int32_t value, bool sync) {
    struct split_input_event out;
    if (!split_input_queue_pop(&queue, &out)) {
        return false;
    }
    return out.type == type && out.code == code && out.value == value &&
           out.sync == (sync ? 1 : 0) && out.reg == 0;
}

static void test_empty_queue(void) {
    reset();
    struct split_input_event out;
    CHECK(split_input_queue_len(&queue) == 0);
    CHECK(!split_input_queue_pop(&queue, &out));
}

static void test_static_initializer_matches_init(void) {
    static struct split_input_event static_slots[2];
    static struct split_input_queue static_queue = SPLIT_INPUT_QUEUE_INITIALIZER(static_slots, 2);
    const struct split_input_event event = ev(EV_KEY, BTN_0, 1, true);
    struct split_input_event out;

    CHECK(split_input_queue_push(&static_queue, &event) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_pop(&static_queue, &out) && out.code == BTN_0);
}

static void test_key_events_keep_their_order(void) {
    reset();
    CHECK(push(EV_KEY, BTN_TOUCH, 1, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_KEY, BTN_0, 1, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_KEY, BTN_0, 0, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_KEY, BTN_TOUCH, 0, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_len(&queue) == 4);
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 1, true));
    CHECK(pop_is(EV_KEY, BTN_0, 1, true));
    CHECK(pop_is(EV_KEY, BTN_0, 0, true));
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 0, true));
    CHECK(split_input_queue_len(&queue) == 0);
}

/* A tap is a press and a release of the same button; neither may disappear. */
static void test_identical_key_events_are_not_merged(void) {
    reset();
    CHECK(push(EV_KEY, BTN_0, 1, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_KEY, BTN_0, 1, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_len(&queue) == 2);
}

static void test_waiting_motion_is_merged(void) {
    reset();
    /* Three pointer reports, each an X without sync and a Y with sync. */
    CHECK(push(EV_REL, REL_X, 3, false) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_REL, REL_Y, -2, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_REL, REL_X, 4, false) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(push(EV_REL, REL_Y, -5, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(push(EV_REL, REL_X, -1, false) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(push(EV_REL, REL_Y, 1, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(split_input_queue_len(&queue) == 2);
    CHECK(pop_is(EV_REL, REL_X, 6, false));
    CHECK(pop_is(EV_REL, REL_Y, -6, true));
}

static void test_scroll_is_merged_separately_from_pointer(void) {
    reset();
    push(EV_REL, REL_WHEEL, 2, true);
    push(EV_REL, REL_X, 1, false);
    push(EV_REL, REL_Y, 1, true);
    CHECK(push(EV_REL, REL_WHEEL, 5, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(split_input_queue_len(&queue) == 3);
    CHECK(pop_is(EV_REL, REL_WHEEL, 7, true));
    CHECK(pop_is(EV_REL, REL_X, 1, false));
    CHECK(pop_is(EV_REL, REL_Y, 1, true));
}

/* The merged entry must still close the report it belongs to. */
static void test_merge_keeps_the_sync_flag(void) {
    reset();
    push(EV_REL, REL_X, 1, false);
    CHECK(push(EV_REL, REL_X, 1, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(pop_is(EV_REL, REL_X, 2, true));

    reset();
    push(EV_REL, REL_X, 1, true);
    CHECK(push(EV_REL, REL_X, 1, false) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(pop_is(EV_REL, REL_X, 2, true));
}

/*
 * The sender has taken the X of a report and a new report arrives: the queue
 * holds Y (closing its report) and then X. The next Y is added to the waiting
 * Y, and the report it closes now ends at the X behind it. Without that the X
 * would wait on the central half for a later report.
 */
static void test_merge_closes_the_report_at_the_last_motion_entry(void) {
    reset();
    push(EV_REL, REL_Y, 1, true);
    push(EV_REL, REL_X, 4, false);
    CHECK(push(EV_REL, REL_Y, 2, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(split_input_queue_len(&queue) == 2);
    CHECK(pop_is(EV_REL, REL_Y, 3, true));
    CHECK(pop_is(EV_REL, REL_X, 4, true));

    /* A merge without sync closes nothing. */
    reset();
    push(EV_REL, REL_X, 1, false);
    push(EV_REL, REL_Y, 1, false);
    CHECK(push(EV_REL, REL_X, 1, false) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(pop_is(EV_REL, REL_X, 2, false));
    CHECK(pop_is(EV_REL, REL_Y, 1, false));
}

/* Motion before a click stays before it, motion after it stays after it. */
static void test_motion_is_not_merged_across_a_key_event(void) {
    reset();
    push(EV_REL, REL_X, 10, true);
    push(EV_KEY, BTN_0, 1, true);
    CHECK(push(EV_REL, REL_X, 20, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_REL, REL_X, 5, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(pop_is(EV_REL, REL_X, 10, true));
    CHECK(pop_is(EV_KEY, BTN_0, 1, true));
    CHECK(pop_is(EV_REL, REL_X, 25, true));
}

static void test_other_event_types_are_not_merged(void) {
    reset();
    CHECK(push(EV_ABS, REL_X, 100, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_ABS, REL_X, 100, true) == SPLIT_INPUT_PUSH_QUEUED);
    /* And they separate motion like a key event does. */
    push(EV_REL, REL_X, 1, true);
    push(EV_ABS, REL_X, 7, true);
    CHECK(push(EV_REL, REL_X, 1, true) == SPLIT_INPUT_PUSH_QUEUED);
}

static void test_devices_are_kept_apart(void) {
    reset();
    struct split_input_event first = ev(EV_REL, REL_X, 1, true);
    struct split_input_event second = ev(EV_REL, REL_X, 2, true);
    struct split_input_event out;
    second.reg = 1;
    CHECK(split_input_queue_push(&queue, &first) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_push(&queue, &second) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_push(&queue, &second) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(split_input_queue_pop(&queue, &out) && out.reg == 0 && out.value == 1);
    CHECK(split_input_queue_pop(&queue, &out) && out.reg == 1 && out.value == 4);
}

static void test_merged_value_saturates(void) {
    reset();
    push(EV_REL, REL_X, INT32_MAX - 1, true);
    CHECK(push(EV_REL, REL_X, 5, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(pop_is(EV_REL, REL_X, INT32_MAX, true));

    reset();
    push(EV_REL, REL_X, INT32_MIN + 1, true);
    CHECK(push(EV_REL, REL_X, -5, true) == SPLIT_INPUT_PUSH_MERGED);
    CHECK(pop_is(EV_REL, REL_X, INT32_MIN, true));
}

/* Any amount of motion fits while the link is stalled. */
static void test_endless_motion_never_fills_the_queue(void) {
    reset();
    push(EV_KEY, BTN_TOUCH, 1, true);
    for (int i = 0; i < 10000; i++) {
        CHECK(push(EV_REL, REL_X, 1, false) != SPLIT_INPUT_PUSH_DROPPED);
        CHECK(push(EV_REL, REL_Y, 1, true) != SPLIT_INPUT_PUSH_DROPPED);
    }
    CHECK(push(EV_KEY, BTN_TOUCH, 0, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_len(&queue) == 4);
    CHECK(queue.lost == 0);
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 1, true));
    CHECK(pop_is(EV_REL, REL_X, 10000, false));
    CHECK(pop_is(EV_REL, REL_Y, 10000, true));
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 0, true));
}

static void fill_with_taps(void) {
    for (int i = 0; i < CAPACITY / 2; i++) {
        CHECK(push(EV_KEY, BTN_0, 1, true) == SPLIT_INPUT_PUSH_QUEUED);
        CHECK(push(EV_KEY, BTN_0, 0, true) == SPLIT_INPUT_PUSH_QUEUED);
    }
    CHECK(split_input_queue_len(&queue) == CAPACITY);
}

static void test_full_queue_gives_up_new_motion(void) {
    reset();
    fill_with_taps();
    CHECK(push(EV_REL, REL_X, 1, true) == SPLIT_INPUT_PUSH_DROPPED);
    CHECK(split_input_queue_len(&queue) == CAPACITY);
    CHECK(queue.lost == 1);
    for (int i = 0; i < CAPACITY / 2; i++) {
        CHECK(pop_is(EV_KEY, BTN_0, 1, true));
        CHECK(pop_is(EV_KEY, BTN_0, 0, true));
    }
}

/* A state change takes the place of waiting motion, wherever that is. */
static void test_full_queue_gives_up_motion_for_a_key_event(void) {
    reset();
    push(EV_KEY, BTN_TOUCH, 1, true);
    push(EV_REL, REL_X, 9, true);
    for (int i = 0; i < (CAPACITY - 2) / 2; i++) {
        push(EV_KEY, BTN_0, 1, true);
        push(EV_KEY, BTN_0, 0, true);
    }
    CHECK(split_input_queue_len(&queue) == CAPACITY);
    CHECK(push(EV_KEY, BTN_TOUCH, 0, true) == SPLIT_INPUT_PUSH_EVICTED);
    CHECK(split_input_queue_len(&queue) == CAPACITY);
    CHECK(queue.lost == 1);
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 1, true));
    for (int i = 0; i < (CAPACITY - 2) / 2; i++) {
        CHECK(pop_is(EV_KEY, BTN_0, 1, true));
        CHECK(pop_is(EV_KEY, BTN_0, 0, true));
    }
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 0, true));
    CHECK(split_input_queue_len(&queue) == 0);
}

/* With nothing but state changes waiting, the newest one wins: it is the
 * state the central half has to end up in. */
static void test_full_queue_of_key_events_gives_up_the_oldest(void) {
    reset();
    push(EV_KEY, BTN_TOUCH, 1, true);
    for (int i = 0; i < CAPACITY - 1; i++) {
        push(EV_KEY, BTN_0, i % 2 == 0, true);
    }
    CHECK(split_input_queue_len(&queue) == CAPACITY);
    CHECK(push(EV_KEY, BTN_TOUCH, 0, true) == SPLIT_INPUT_PUSH_EVICTED);
    CHECK(queue.lost == 1);
    for (int i = 0; i < CAPACITY - 1; i++) {
        CHECK(pop_is(EV_KEY, BTN_0, i % 2 == 0, true));
    }
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 0, true));
}

/* Head and tail travel round the storage many times. */
static void test_wraparound(void) {
    reset();
    for (int round = 0; round < 5 * CAPACITY; round++) {
        CHECK(push(EV_KEY, BTN_0, round, true) == SPLIT_INPUT_PUSH_QUEUED);
        CHECK(push(EV_REL, REL_X, round, true) == SPLIT_INPUT_PUSH_QUEUED);
        CHECK(push(EV_REL, REL_X, 1, true) == SPLIT_INPUT_PUSH_MERGED);
        CHECK(push(EV_KEY, BTN_TOUCH, round, true) == SPLIT_INPUT_PUSH_QUEUED);
        CHECK(pop_is(EV_KEY, BTN_0, round, true));
        CHECK(pop_is(EV_REL, REL_X, round + 1, true));
        CHECK(pop_is(EV_KEY, BTN_TOUCH, round, true));
    }
    CHECK(split_input_queue_len(&queue) == 0);
    CHECK(queue.lost == 0);
}

/* Eviction from the middle of a wrapped queue keeps the order of the rest. */
static void test_eviction_in_a_wrapped_queue(void) {
    reset();
    for (int i = 0; i < CAPACITY - 2; i++) {
        push(EV_KEY, BTN_0, i, true);
    }
    for (int i = 0; i < CAPACITY - 2; i++) {
        CHECK(pop_is(EV_KEY, BTN_0, i, true));
    }
    /* head is now near the end of the storage */
    push(EV_KEY, BTN_0, 100, true);
    push(EV_KEY, BTN_0, 101, true);
    push(EV_KEY, BTN_0, 102, true);
    push(EV_REL, REL_Y, 7, true);
    for (int i = 0; i < CAPACITY - 4; i++) {
        push(EV_KEY, BTN_0, 200 + i, true);
    }
    CHECK(split_input_queue_len(&queue) == CAPACITY);
    CHECK(push(EV_KEY, BTN_TOUCH, 0, true) == SPLIT_INPUT_PUSH_EVICTED);
    CHECK(pop_is(EV_KEY, BTN_0, 100, true));
    CHECK(pop_is(EV_KEY, BTN_0, 101, true));
    CHECK(pop_is(EV_KEY, BTN_0, 102, true));
    for (int i = 0; i < CAPACITY - 4; i++) {
        CHECK(pop_is(EV_KEY, BTN_0, 200 + i, true));
    }
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 0, true));
    CHECK(split_input_queue_len(&queue) == 0);
}

static void test_zero_capacity_queue_is_harmless(void) {
    struct split_input_queue none;
    struct split_input_event out;
    const struct split_input_event event = ev(EV_KEY, BTN_0, 1, true);
    split_input_queue_init(&none, NULL, 0);
    CHECK(split_input_queue_push(&none, &event) == SPLIT_INPUT_PUSH_DROPPED);
    CHECK(none.lost == 1);
    CHECK(!split_input_queue_pop(&none, &out));
}

static void test_drop_zero_rel_filters_and_preserves_sync(void) {
    /* 1. Horizontal-only move: X=5 (no sync), Y=0 (sync) -> X=5 gets sync=1, Y=0 filtered. */
    reset();
    split_input_queue_set_drop_zero_rel(&queue, true);
    CHECK(push(EV_REL, REL_X, 5, false) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(push(EV_REL, REL_Y, 0, true) == SPLIT_INPUT_PUSH_FILTERED);
    CHECK(split_input_queue_len(&queue) == 1);
    CHECK(pop_is(EV_REL, REL_X, 5, true));

    /* 2. Vertical-only move: X=0 (no sync), Y=-3 (sync) -> X=0 filtered, Y=-3 queued. */
    reset();
    split_input_queue_set_drop_zero_rel(&queue, true);
    CHECK(push(EV_REL, REL_X, 0, false) == SPLIT_INPUT_PUSH_FILTERED);
    CHECK(push(EV_REL, REL_Y, -3, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(split_input_queue_len(&queue) == 1);
    CHECK(pop_is(EV_REL, REL_Y, -3, true));

    /* 3. Both axes zero: neither event is queued. */
    reset();
    split_input_queue_set_drop_zero_rel(&queue, true);
    CHECK(push(EV_REL, REL_X, 0, false) == SPLIT_INPUT_PUSH_FILTERED);
    CHECK(push(EV_REL, REL_Y, 0, true) == SPLIT_INPUT_PUSH_FILTERED);
    CHECK(split_input_queue_len(&queue) == 0);

    /* 4. X=5 (no sync) already popped before Y=0 (sync) arrives: Y=0 sync MUST be queued. */
    reset();
    split_input_queue_set_drop_zero_rel(&queue, true);
    CHECK(push(EV_REL, REL_X, 5, false) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(pop_is(EV_REL, REL_X, 5, false));
    CHECK(push(EV_REL, REL_Y, 0, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(pop_is(EV_REL, REL_Y, 0, true));
    /* Next redundant zero sync with nothing unsynced is filtered again. */
    CHECK(push(EV_REL, REL_Y, 0, true) == SPLIT_INPUT_PUSH_FILTERED);
    CHECK(split_input_queue_len(&queue) == 0);

    /* 5. Key release (value=0) is never filtered. */
    CHECK(push(EV_KEY, BTN_TOUCH, 0, true) == SPLIT_INPUT_PUSH_QUEUED);
    CHECK(pop_is(EV_KEY, BTN_TOUCH, 0, true));
}

int main(void) {
    test_empty_queue();
    test_static_initializer_matches_init();
    test_key_events_keep_their_order();
    test_identical_key_events_are_not_merged();
    test_waiting_motion_is_merged();
    test_scroll_is_merged_separately_from_pointer();
    test_merge_keeps_the_sync_flag();
    test_merge_closes_the_report_at_the_last_motion_entry();
    test_motion_is_not_merged_across_a_key_event();
    test_other_event_types_are_not_merged();
    test_devices_are_kept_apart();
    test_merged_value_saturates();
    test_endless_motion_never_fills_the_queue();
    test_full_queue_gives_up_new_motion();
    test_full_queue_gives_up_motion_for_a_key_event();
    test_full_queue_of_key_events_gives_up_the_oldest();
    test_wraparound();
    test_eviction_in_a_wrapped_queue();
    test_zero_capacity_queue_is_harmless();
    test_drop_zero_rel_filters_and_preserves_sync();

    if (failures != 0) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split input queue (20 cases)\n");
    return 0;
}

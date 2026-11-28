/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Bounded queue of trackpad input events waiting to be sent from the
 * peripheral half to the central half. See src/split_input_relay.c for why
 * the events are queued at all.
 *
 * The queue never blocks. While the radio link is slow, relative motion
 * (pointer, scroll, zoom) piles up; it is merged into the entries that are
 * already waiting, so the total travel is kept and the queue does not grow.
 * A merged event that closes a report (sync) closes it at the newest waiting
 * motion entry, so no axis is left behind on the central half.
 * Button and touch state changes are never merged, and they are the last
 * thing to be given up when the queue is full: a lost release would leave a
 * button or the touch layer stuck on the central half.
 *
 * Pure C, no Zephyr dependency, so the host tests compile this file as is.
 * The caller provides the locking.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Relative events (INPUT_EV_REL); the only type that is merged. */
#define SPLIT_INPUT_TYPE_REL 0x02

struct split_input_event {
    uint8_t reg;
    uint8_t sync;
    uint8_t type;
    uint16_t code;
    int32_t value;
};

struct split_input_queue {
    struct split_input_event *slots;
    size_t capacity;
    size_t head;
    size_t count;
    /* Events given up because the queue was full. */
    uint32_t lost;
    /* Bitmask of reg indices (< 32) with an unsynced motion already popped. */
    uint32_t unsynced_reg_mask;
    /* Drop redundant zero-valued relative motion events when safe. */
    bool drop_zero_rel;
};

#define SPLIT_INPUT_QUEUE_INITIALIZER(_slots, _capacity)                                           \
    {                                                                                              \
        .slots = (_slots),                                                                         \
        .capacity = (_capacity),                                                                   \
        .head = 0,                                                                                 \
        .count = 0,                                                                                \
        .lost = 0,                                                                                 \
        .unsynced_reg_mask = 0,                                                                    \
        .drop_zero_rel = false,                                                                    \
    }

enum split_input_push_result {
    /* Appended as a new entry. */
    SPLIT_INPUT_PUSH_QUEUED,
    /* Added to a waiting relative event of the same device and code. */
    SPLIT_INPUT_PUSH_MERGED,
    /* Queue full: this relative event was given up. */
    SPLIT_INPUT_PUSH_DROPPED,
    /* Queue full: an older entry was given up to make room for this one. */
    SPLIT_INPUT_PUSH_EVICTED,
    /* Zero-valued relative motion skipped without losing a sync frame. */
    SPLIT_INPUT_PUSH_FILTERED,
};

void split_input_queue_init(struct split_input_queue *queue, struct split_input_event *slots,
                            size_t capacity);

void split_input_queue_set_drop_zero_rel(struct split_input_queue *queue, bool enabled);

enum split_input_push_result split_input_queue_push(struct split_input_queue *queue,
                                                    const struct split_input_event *event);

/* Oldest entry first. Returns false when the queue is empty. */
bool split_input_queue_pop(struct split_input_queue *queue, struct split_input_event *event);

size_t split_input_queue_len(const struct split_input_queue *queue);

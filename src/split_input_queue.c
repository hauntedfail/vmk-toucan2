/* SPDX-License-Identifier: MIT */

/* See split_input_queue.h. */

#include "split_input_queue.h"

static size_t slot_index(const struct split_input_queue *queue, size_t position) {
    return (queue->head + position) % queue->capacity;
}

static struct split_input_event *slot_at(const struct split_input_queue *queue, size_t position) {
    return &queue->slots[slot_index(queue, position)];
}

static bool is_motion(const struct split_input_event *event) {
    return event->type == SPLIT_INPUT_TYPE_REL;
}

static int32_t saturating_add(int32_t a, int32_t b) {
    const int64_t sum = (int64_t)a + (int64_t)b;

    if (sum > INT32_MAX) {
        return INT32_MAX;
    }
    if (sum < INT32_MIN) {
        return INT32_MIN;
    }
    return (int32_t)sum;
}

/*
 * The waiting entry that `event` can be added to: the same device and code,
 * with nothing but motion queued after it. Looking further back would move
 * motion across a button or touch change.
 */
static struct split_input_event *find_merge_target(const struct split_input_queue *queue,
                                                   const struct split_input_event *event) {
    for (size_t position = queue->count; position > 0; position--) {
        struct split_input_event *waiting = slot_at(queue, position - 1);

        if (!is_motion(waiting)) {
            return NULL;
        }
        if (waiting->reg == event->reg && waiting->code == event->code) {
            return waiting;
        }
    }
    return NULL;
}

/* Remove the entry at `position`, keeping the order of the others. */
static void remove_at(struct split_input_queue *queue, size_t position) {
    for (size_t i = position; i + 1 < queue->count; i++) {
        *slot_at(queue, i) = *slot_at(queue, i + 1);
    }
    queue->count--;
}

/* The oldest waiting motion, or the oldest entry when there is no motion. */
static size_t eviction_position(const struct split_input_queue *queue) {
    for (size_t position = 0; position < queue->count; position++) {
        if (is_motion(slot_at(queue, position))) {
            return position;
        }
    }
    return 0;
}

void split_input_queue_init(struct split_input_queue *queue, struct split_input_event *slots,
                            size_t capacity) {
    queue->slots = slots;
    queue->capacity = capacity;
    queue->head = 0;
    queue->count = 0;
    queue->lost = 0;
}

enum split_input_push_result split_input_queue_push(struct split_input_queue *queue,
                                                    const struct split_input_event *event) {
    enum split_input_push_result result = SPLIT_INPUT_PUSH_QUEUED;

    if (queue->capacity == 0) {
        queue->lost++;
        return SPLIT_INPUT_PUSH_DROPPED;
    }

    if (is_motion(event)) {
        struct split_input_event *target = find_merge_target(queue, event);

        if (target != NULL) {
            target->value = saturating_add(target->value, event->value);
            if (event->sync) {
                /*
                 * The report this event closes now ends at the newest waiting
                 * motion entry, which may be one of another axis queued after
                 * the target. Everything from the target to there is motion.
                 */
                slot_at(queue, queue->count - 1)->sync = 1;
            }
            return SPLIT_INPUT_PUSH_MERGED;
        }
    }

    if (queue->count == queue->capacity) {
        queue->lost++;
        if (is_motion(event)) {
            return SPLIT_INPUT_PUSH_DROPPED;
        }
        remove_at(queue, eviction_position(queue));
        result = SPLIT_INPUT_PUSH_EVICTED;
    }

    *slot_at(queue, queue->count) = *event;
    queue->count++;
    return result;
}

bool split_input_queue_pop(struct split_input_queue *queue, struct split_input_event *event) {
    if (queue->count == 0) {
        return false;
    }

    *event = queue->slots[queue->head];
    queue->head = slot_index(queue, 1);
    queue->count--;
    return true;
}

size_t split_input_queue_len(const struct split_input_queue *queue) { return queue->count; }

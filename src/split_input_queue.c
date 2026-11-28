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
    queue->unsynced_reg_mask = 0;
    queue->drop_zero_rel = false;
}

void split_input_queue_set_drop_zero_rel(struct split_input_queue *queue, bool enabled) {
    queue->drop_zero_rel = enabled;
}

/* Newest trailing motion entry for `reg` (stopping at any non-motion entry). */
static struct split_input_event *find_trailing_motion_for_reg(struct split_input_queue *queue,
                                                              uint8_t reg) {
    for (size_t position = queue->count; position > 0; position--) {
        struct split_input_event *waiting = slot_at(queue, position - 1);

        if (!is_motion(waiting)) {
            return NULL;
        }
        if (waiting->reg == reg) {
            return waiting;
        }
    }
    return NULL;
}

static bool has_unsynced_sent(const struct split_input_queue *queue, uint8_t reg) {
    if (reg >= 32) {
        return true;
    }
    return (queue->unsynced_reg_mask & (UINT32_C(1) << reg)) != 0;
}

enum split_input_push_result split_input_queue_push(struct split_input_queue *queue,
                                                    const struct split_input_event *event) {
    enum split_input_push_result result = SPLIT_INPUT_PUSH_QUEUED;

    if (queue->drop_zero_rel && is_motion(event) && event->value == 0) {
        if (!event->sync) {
            return SPLIT_INPUT_PUSH_FILTERED;
        }
        struct split_input_event *trailing = find_trailing_motion_for_reg(queue, event->reg);
        if (trailing != NULL) {
            trailing->sync = 1;
            return SPLIT_INPUT_PUSH_FILTERED;
        }
        if (!has_unsynced_sent(queue, event->reg)) {
            return SPLIT_INPUT_PUSH_FILTERED;
        }
    }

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

    if (event->reg < 32) {
        const uint32_t bit = UINT32_C(1) << event->reg;
        if (event->sync) {
            queue->unsynced_reg_mask &= ~bit;
        } else if (is_motion(event)) {
            queue->unsynced_reg_mask |= bit;
        }
    }
    return true;
}

size_t split_input_queue_len(const struct split_input_queue *queue) { return queue->count; }

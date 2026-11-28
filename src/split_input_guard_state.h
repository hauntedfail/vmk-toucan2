/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Bounded tracker of pressed peripheral input keys/buttons on the central
 * half (for example INPUT_BTN_TOUCH for Layer 4 and trackpad mouse buttons).
 *
 * When a split peripheral disconnects while a touch or mouse button is held,
 * ZMK v0.3.0 clears the peripheral's GATT input subscription without
 * synthesizing key-up events. Draining this tracker on disconnect lets the
 * central half synthesize releases for every still-held input code.
 *
 * Pure C with no Zephyr dependency so host unit tests compile it directly.
 * The caller provides locking.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Matches Zephyr's INPUT_EV_KEY. */
#define SPLIT_INPUT_GUARD_TYPE_KEY 0x01

#define SPLIT_INPUT_GUARD_MAX_HELD 16

struct split_input_held_key {
    uint8_t reg;
    uint16_t code;
};

struct split_input_guard_state {
    struct split_input_held_key entries[SPLIT_INPUT_GUARD_MAX_HELD];
    size_t count;
    uint32_t overflows;
};

void split_input_guard_init(struct split_input_guard_state *state);

/*
 * Observe one peripheral input event. Only INPUT_EV_KEY events modify the
 * held set; non-zero value marks (reg, code) held and zero clears it.
 */
void split_input_guard_record(struct split_input_guard_state *state, uint8_t reg, uint8_t type,
                              uint16_t code, int32_t value);

/*
 * Copy up to `max_out` currently held keys into `out` and clear the held set.
 * Returns the number of keys written to `out`.
 */
size_t split_input_guard_drain_all(struct split_input_guard_state *state,
                                   struct split_input_held_key *out, size_t max_out);

size_t split_input_guard_held_count(const struct split_input_guard_state *state);

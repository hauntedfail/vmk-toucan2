/* SPDX-License-Identifier: MIT */

/* See split_input_guard_state.h. */

#include "split_input_guard_state.h"

#include <string.h>

void split_input_guard_init(struct split_input_guard_state *state) {
    memset(state, 0, sizeof(*state));
}

static int find_entry(const struct split_input_guard_state *state, uint8_t reg, uint16_t code) {
    for (size_t i = 0; i < state->count; i++) {
        if (state->entries[i].reg == reg && state->entries[i].code == code) {
            return (int)i;
        }
    }
    return -1;
}

void split_input_guard_record(struct split_input_guard_state *state, uint8_t reg, uint8_t type,
                              uint16_t code, int32_t value) {
    if (type != SPLIT_INPUT_GUARD_TYPE_KEY) {
        return;
    }

    const int idx = find_entry(state, reg, code);

    if (value != 0) {
        if (idx >= 0) {
            return;
        }
        if (state->count >= SPLIT_INPUT_GUARD_MAX_HELD) {
            state->overflows++;
            return;
        }
        state->entries[state->count] = (struct split_input_held_key){.reg = reg, .code = code};
        state->count++;
        return;
    }

    if (idx < 0) {
        return;
    }

    for (size_t i = (size_t)idx; i + 1 < state->count; i++) {
        state->entries[i] = state->entries[i + 1];
    }
    state->count--;
}

size_t split_input_guard_drain_all(struct split_input_guard_state *state,
                                   struct split_input_held_key *out, size_t max_out) {
    const size_t n = state->count < max_out ? state->count : max_out;

    for (size_t i = 0; i < n; i++) {
        out[i] = state->entries[i];
    }
    state->count = 0;
    return n;
}

size_t split_input_guard_held_count(const struct split_input_guard_state *state) {
    return state->count;
}

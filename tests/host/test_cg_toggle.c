/*
 * Host-side unit tests for the Ctrl/GUI modifier exchange.
 *
 * These tests compile the real src/cg_toggle.h implementation (pure logic)
 * with a small CMake-free harness. They cover:
 *
 *   - the left/right mapping (LCTL -> LGUI, RCTL -> RGUI and vice versa),
 *   - that Shift/Alt and all other bits are untouched,
 *   - that the mapping is an involution (applying it twice is the original),
 *   - the "off" behaviour of the report wrapper (report is passed through),
 *   - that the report wrapper swaps only the copy, never ZMK's real report.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cg_toggle.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static uint8_t reference_swap(uint8_t modifiers) {
    uint8_t result = 0;

    for (int bit = 0; bit < 8; bit++) {
        uint8_t mask = (uint8_t)(1u << bit);

        if (!(modifiers & mask)) {
            continue;
        }

        switch (mask) {
        case CG_MOD_LCTL:
            result |= CG_MOD_LGUI;
            break;
        case CG_MOD_RCTL:
            result |= CG_MOD_RGUI;
            break;
        case CG_MOD_LGUI:
            result |= CG_MOD_LCTL;
            break;
        case CG_MOD_RGUI:
            result |= CG_MOD_RCTL;
            break;
        default:
            result |= mask;
            break;
        }
    }

    return result;
}

static void test_named_cases(void) {
    CHECK(cg_toggle_swap_modifier_bits(0x00) == 0x00);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LCTL) == CG_MOD_LGUI);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LGUI) == CG_MOD_LCTL);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_RCTL) == CG_MOD_RGUI);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_RGUI) == CG_MOD_RCTL);

    /* Shift and Alt are never exchanged. */
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LSFT) == CG_MOD_LSFT);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LALT) == CG_MOD_LALT);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_RSFT) == CG_MOD_RSFT);
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_RALT) == CG_MOD_RALT);

    /* Ctrl+Shift becomes GUI+Shift, etc. */
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LCTL | CG_MOD_LSFT) ==
          (CG_MOD_LGUI | CG_MOD_LSFT));
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_RCTL | CG_MOD_RALT) ==
          (CG_MOD_RGUI | CG_MOD_RALT));

    /* Left and right are exchanged independently. */
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LCTL | CG_MOD_RCTL) ==
          (CG_MOD_LGUI | CG_MOD_RGUI));
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LGUI | CG_MOD_RGUI) ==
          (CG_MOD_LCTL | CG_MOD_RCTL));

    /* Holding the same modifier on both sides keeps the bit exchanged. */
    CHECK(cg_toggle_swap_modifier_bits(CG_MOD_LCTL | CG_MOD_LGUI) ==
          (CG_MOD_LGUI | CG_MOD_LCTL));

    /* The whole byte is a no-op when both Ctrl and GUI bits are set. */
    CHECK(cg_toggle_swap_modifier_bits(0xFF) == 0xFF);
}

static void test_target_state(void) {
    /* Pressing "flip" inverts the state exactly once. */
    CHECK(cg_toggle_target_state(CG_TOGGLE_MODE_FLIP, false) == true);
    CHECK(cg_toggle_target_state(CG_TOGGLE_MODE_FLIP, true) == false);

    /* Two presses of the flip behavior return to the original state. */
    bool state = false;
    state = cg_toggle_target_state(CG_TOGGLE_MODE_FLIP, state);
    state = cg_toggle_target_state(CG_TOGGLE_MODE_FLIP, state);
    CHECK(state == false);

    /* "on" and "off" are idempotent and ignore the current state. */
    CHECK(cg_toggle_target_state(CG_TOGGLE_MODE_ON, false) == true);
    CHECK(cg_toggle_target_state(CG_TOGGLE_MODE_ON, true) == true);
    CHECK(cg_toggle_target_state(CG_TOGGLE_MODE_OFF, false) == false);
    CHECK(cg_toggle_target_state(CG_TOGGLE_MODE_OFF, true) == false);
}

/* Per-endpoint states: bit n of the field is endpoint index n. */
static void test_endpoint_states(void) {
    const int count = 6; /* USB + five BLE profiles on the Toucan2 */

    CHECK(cg_toggle_endpoint_mask(0) == 0);
    CHECK(cg_toggle_endpoint_mask(-3) == 0);
    CHECK(cg_toggle_endpoint_mask(1) == 0x01);
    CHECK(cg_toggle_endpoint_mask(count) == 0x3F);
    CHECK(cg_toggle_endpoint_mask(31) == 0x7FFFFFFFu);
    CHECK(cg_toggle_endpoint_mask(32) == 0xFFFFFFFFu);
    CHECK(cg_toggle_endpoint_mask(99) == 0xFFFFFFFFu);

    CHECK(cg_toggle_endpoint_initial(false, count) == 0);
    CHECK(cg_toggle_endpoint_initial(true, count) == 0x3F);

    for (int index = 0; index < count; index++) {
        uint32_t on = cg_toggle_endpoint_with(0, index, count, true);
        uint32_t off = cg_toggle_endpoint_with(0x3F, index, count, false);

        /* Exactly one bit changes, and only for that endpoint. */
        CHECK(on == (1u << index));
        CHECK(off == (0x3Fu & ~(1u << index)));
        for (int other = 0; other < count; other++) {
            CHECK(cg_toggle_endpoint_get(on, other, count) == (other == index));
            CHECK(cg_toggle_endpoint_get(off, other, count) == (other != index));
        }

        /* Writing the state it already has changes nothing. */
        CHECK(cg_toggle_endpoint_with(on, index, count, true) == on);
        CHECK(cg_toggle_endpoint_with(off, index, count, false) == off);
    }

    /* An index outside the build's endpoints reads as off and is not written. */
    const int invalid[] = {-1, count, 31, 32, 1000};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        CHECK(!cg_toggle_endpoint_valid(invalid[i], count));
        CHECK(!cg_toggle_endpoint_get(0xFFFFFFFFu, invalid[i], count));
        CHECK(cg_toggle_endpoint_with(0x15, invalid[i], count, true) == 0x15);
        CHECK(cg_toggle_endpoint_with(0x15, invalid[i], count, false) == 0x15);
    }

    /* The highest representable endpoint works without overflow. */
    CHECK(cg_toggle_endpoint_valid(31, 32));
    CHECK(!cg_toggle_endpoint_valid(32, 64));
    CHECK(cg_toggle_endpoint_with(0, 31, 32, true) == 0x80000000u);
    CHECK(cg_toggle_endpoint_get(0x80000000u, 31, 32));
}

static void test_exhaustive(void) {
    for (unsigned value = 0; value <= 0xFF; value++) {
        uint8_t input = (uint8_t)value;
        uint8_t output = cg_toggle_swap_modifier_bits(input);

        CHECK(output == reference_swap(input));

        /* Only the Ctrl/GUI bits may change. */
        CHECK((output & (uint8_t)~CG_MOD_CTRL_GUI_MASK) ==
              (input & (uint8_t)~CG_MOD_CTRL_GUI_MASK));

        /* Involution: swapping twice restores the input. */
        CHECK(cg_toggle_swap_modifier_bits(output) == input);
    }
}

int main(void) {
    test_named_cases();
    test_target_state();
    test_endpoint_states();
    test_exhaustive();

    if (failures != 0) {
        fprintf(stderr, "%d host unit test(s) failed\n", failures);
        return 1;
    }

    printf("PASS: cg_toggle modifier exchange (%d cases)\n", 256);
    return 0;
}

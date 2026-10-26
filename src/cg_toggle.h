/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Plain modifier bit masks, kept independent of any Zephyr header so that the
 * translation itself can be unit tested on the host.
 *
 * These values are the low byte of a boot-protocol / report-protocol keyboard
 * modifier field (HID usage page 0x07, usages 0xE0-0xE7).
 */
#define CG_MOD_LCTL 0x01
#define CG_MOD_LSFT 0x02
#define CG_MOD_LALT 0x04
#define CG_MOD_LGUI 0x08
#define CG_MOD_RCTL 0x10
#define CG_MOD_RSFT 0x20
#define CG_MOD_RALT 0x40
#define CG_MOD_RGUI 0x80

#define CG_MOD_CTRL_GUI_MASK (CG_MOD_LCTL | CG_MOD_RCTL | CG_MOD_LGUI | CG_MOD_RGUI)

/*
 * Exchange left Ctrl <-> left GUI and right Ctrl <-> right GUI.
 *
 * Every other modifier (Shift/Alt) is left untouched, so "Ctrl + Shift" is
 * reported as "GUI + Shift" and so on. The function is an involution:
 * applying it twice returns the original value, and it never changes bits it
 * is not supposed to change.
 *
 * @param modifiers Modifier bit field taken from a keyboard report.
 * @return The modifier bit field to send to the host.
 */
static inline uint8_t cg_toggle_swap_modifier_bits(uint8_t modifiers) {
    uint8_t swapped = modifiers & (uint8_t)~CG_MOD_CTRL_GUI_MASK;

    if (modifiers & CG_MOD_LCTL) {
        swapped |= CG_MOD_LGUI;
    }
    if (modifiers & CG_MOD_RCTL) {
        swapped |= CG_MOD_RGUI;
    }
    if (modifiers & CG_MOD_LGUI) {
        swapped |= CG_MOD_LCTL;
    }
    if (modifiers & CG_MOD_RGUI) {
        swapped |= CG_MOD_RCTL;
    }

    return swapped;
}

/* Current state of the Ctrl/GUI swap. Defaults to false (swap off). */
bool cg_toggle_is_enabled(void);

/*
 * Set the Ctrl/GUI swap state and immediately push an updated keyboard report
 * to the active endpoint so a modifier that is held while the state changes is
 * re-reported correctly.
 */
void cg_toggle_set_enabled(bool enabled);

/* What a behavior instance with a given toggle mode does. */
enum cg_toggle_mode {
    CG_TOGGLE_MODE_FLIP,
    CG_TOGGLE_MODE_ON,
    CG_TOGGLE_MODE_OFF,
};

/*
 * Compute the state a press should result in.
 *
 * "flip" inverts the current state, "on" always enables and "off" always
 * disables the exchange. Release events do not call this function at all, so
 * one physical press produces exactly one state change.
 */
static inline bool cg_toggle_target_state(enum cg_toggle_mode mode, bool current_state) {
    switch (mode) {
    case CG_TOGGLE_MODE_ON:
        return true;
    case CG_TOGGLE_MODE_OFF:
        return false;
    case CG_TOGGLE_MODE_FLIP:
    default:
        return !current_state;
    }
}

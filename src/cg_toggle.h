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

/*
 * Swap state per endpoint.
 *
 * The half that talks to the hosts keeps one state for each endpoint it can
 * send to (USB, and every BLE profile), because the hosts differ: a Mac wants
 * the swap on, a Windows PC wants it off. Bit n of the bit field is the state
 * of endpoint index n, as numbered by zmk_endpoint_instance_to_index().
 *
 * These helpers are pure and return new values; `count` is the number of
 * endpoints of the build. An index outside 0..count-1 reads as "off" and
 * cannot be written.
 */
#define CG_TOGGLE_MAX_ENDPOINTS 32

static inline bool cg_toggle_endpoint_valid(int index, int count) {
    return index >= 0 && index < count && index < CG_TOGGLE_MAX_ENDPOINTS;
}

/* The bits that belong to `count` endpoints. */
static inline uint32_t cg_toggle_endpoint_mask(int count) {
    if (count <= 0) {
        return 0;
    }
    if (count >= CG_TOGGLE_MAX_ENDPOINTS) {
        return UINT32_MAX;
    }
    return (UINT32_C(1) << count) - 1;
}

static inline bool cg_toggle_endpoint_get(uint32_t states, int index, int count) {
    return cg_toggle_endpoint_valid(index, count) && ((states >> index) & 1u) != 0;
}

static inline uint32_t cg_toggle_endpoint_with(uint32_t states, int index, int count,
                                               bool enabled) {
    if (!cg_toggle_endpoint_valid(index, count)) {
        return states;
    }

    uint32_t bit = UINT32_C(1) << index;
    return enabled ? (states | bit) : (states & ~bit);
}

/*
 * States to start from when none have been stored yet: every endpoint takes
 * the single state that older firmware kept for the whole keyboard, so an
 * update does not change what any host receives.
 */
static inline uint32_t cg_toggle_endpoint_initial(bool legacy_enabled, int count) {
    return legacy_enabled ? cg_toggle_endpoint_mask(count) : 0;
}

/*
 * Current state of the Ctrl/GUI swap for the endpoint the keyboard is sending
 * to. Defaults to false (swap off).
 */
bool cg_toggle_is_enabled(void);

/*
 * Set the Ctrl/GUI swap state of the current endpoint and immediately push an
 * updated keyboard report to it, so a modifier that is held while the state
 * changes is re-reported correctly. Other endpoints keep their state.
 */
void cg_toggle_set_enabled(bool enabled);

/*
 * Register an optional callback invoked whenever the swap state changes, is
 * restored from settings, or encounters/clears a settings save error.
 */
void cg_toggle_set_change_callback(void (*cb)(void));

/*
 * Return the status code of the most recent settings save (0 on success or
 * before any save, negative errno if settings_save_one() failed).
 */
int cg_toggle_last_save_error(void);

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

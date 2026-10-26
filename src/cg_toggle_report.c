/*
 * Copyright (c) 2024 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * HID report wrapper for the Ctrl/GUI exchange.
 *
 * ZMK sends HID reports by reading the keyboard report through
 * zmk_hid_get_keyboard_report() (BLE HOG and USB HID), or the boot-protocol
 * report through zmk_hid_get_boot_report() when the USB boot protocol is
 * enabled. The linker's --wrap option redirects every reference to those
 * functions to the wrappers below, which return a copy of the report with the
 * Ctrl/GUI modifier bits exchanged when the swap is enabled.
 *
 * The real report (the logical state ZMK maintains) is never modified. Only
 * the bytes that are sent to the host are affected, which makes the exchange
 * independent of:
 *
 *   - the keymap / layers,
 *   - how a keycode was produced (key press, mod-tap hold, sticky key, macro,
 *     combo, key toggle, key repeat, embedded modifiers, trackpad input
 *     processors, ...),
 *   - press/release bookkeeping: releases act on the untouched logical state,
 *     so toggling the swap while keys are held cannot lose a release or leave
 *     a modifier stuck.
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zmk/hid.h>

#include "cg_toggle.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if IS_ENABLED(CONFIG_ZMK_CG_TOGGLE_DEBUG)
#define CG_REPORT_LOG(...) LOG_DBG(__VA_ARGS__)
#else
#define CG_REPORT_LOG(...)
#endif

#if (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

struct zmk_hid_keyboard_report *__real_zmk_hid_get_keyboard_report(void);

static struct zmk_hid_keyboard_report cg_toggle_keyboard_report;

struct zmk_hid_keyboard_report *__wrap_zmk_hid_get_keyboard_report(void) {
    struct zmk_hid_keyboard_report *report = __real_zmk_hid_get_keyboard_report();

    if (!cg_toggle_is_enabled()) {
        return report;
    }

    cg_toggle_keyboard_report = *report;
    cg_toggle_keyboard_report.body.modifiers =
        cg_toggle_swap_modifier_bits(report->body.modifiers);

    CG_REPORT_LOG("keyboard modifiers 0x%02X -> 0x%02X", report->body.modifiers,
                  cg_toggle_keyboard_report.body.modifiers);
    return &cg_toggle_keyboard_report;
}

#if IS_ENABLED(CONFIG_ZMK_USB_BOOT)

zmk_hid_boot_report_t *__real_zmk_hid_get_boot_report(void);

static zmk_hid_boot_report_t cg_toggle_boot_report;

zmk_hid_boot_report_t *__wrap_zmk_hid_get_boot_report(void) {
    zmk_hid_boot_report_t *report = __real_zmk_hid_get_boot_report();

    if (!cg_toggle_is_enabled()) {
        return report;
    }

    cg_toggle_boot_report = *report;
    cg_toggle_boot_report.modifiers = cg_toggle_swap_modifier_bits(report->modifiers);

    CG_REPORT_LOG("boot modifiers 0x%02X -> 0x%02X", report->modifiers,
                  cg_toggle_boot_report.modifiers);
    return &cg_toggle_boot_report;
}

#endif /* IS_ENABLED(CONFIG_ZMK_USB_BOOT) */

#endif /* central HID build */

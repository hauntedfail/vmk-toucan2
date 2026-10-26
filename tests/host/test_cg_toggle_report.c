/*
 * Host-side unit test for the HID report wrapper (src/cg_toggle_report.c).
 *
 * The real report wrapper is compiled against small stubs for the Zephyr/ZMK
 * headers. The test verifies:
 *
 *   - with the swap off, the real ZMK report pointer is returned unchanged,
 *   - with the swap on, a copy is returned and only the Ctrl/GUI bits differ,
 *   - the real report (ZMK's logical state) is never modified,
 *   - the key bytes of the report are untouched,
 *   - turning the swap off returns to the untouched real report.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cg_toggle.h"

#include <zmk/hid.h>

/* Implemented by src/cg_toggle_report.c. */
struct zmk_hid_keyboard_report *__wrap_zmk_hid_get_keyboard_report(void);

/* Stub of the ZMK state used by the wrapper. */
static struct zmk_hid_keyboard_report real_report;
static bool swap_enabled;

/* The wrapper calls the real getter through the linker --wrap alias. */
struct zmk_hid_keyboard_report *__real_zmk_hid_get_keyboard_report(void) {
    return &real_report;
}

/* Stubs for the state API implemented by src/cg_toggle.c. */
bool cg_toggle_is_enabled(void) { return swap_enabled; }

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static void reset_report(uint8_t modifiers) {
    memset(&real_report, 0, sizeof(real_report));
    real_report.report_id = 0x01;
    real_report.body.modifiers = modifiers;
    real_report.body.keys[0] = 0x04; /* 'a' is held */
}

int main(void) {
    /* Swap off: the real report is passed through by pointer. */
    reset_report(CG_MOD_LCTL | CG_MOD_LSFT);
    swap_enabled = false;
    struct zmk_hid_keyboard_report *off_report = __wrap_zmk_hid_get_keyboard_report();
    CHECK(off_report == &real_report);
    CHECK(off_report->body.modifiers == (CG_MOD_LCTL | CG_MOD_LSFT));

    /* Swap on: a copy is returned, only the Ctrl/GUI bits are exchanged. */
    swap_enabled = true;
    struct zmk_hid_keyboard_report *on_report = __wrap_zmk_hid_get_keyboard_report();
    CHECK(on_report != &real_report);
    CHECK(on_report->report_id == real_report.report_id);
    CHECK(on_report->body.modifiers == (CG_MOD_LGUI | CG_MOD_LSFT));
    CHECK(memcmp(&on_report->body, &real_report.body, sizeof(on_report->body)) != 0);
    CHECK(on_report->body.keys[0] == 0x04);

    /* The real ZMK report must never be modified. */
    CHECK(real_report.body.modifiers == (CG_MOD_LCTL | CG_MOD_LSFT));
    CHECK(real_report.body.keys[0] == 0x04);

    /* Right-hand side mapping and preservation of Alt. */
    reset_report(CG_MOD_RCTL | CG_MOD_RALT);
    struct zmk_hid_keyboard_report *right_report = __wrap_zmk_hid_get_keyboard_report();
    CHECK(right_report->body.modifiers == (CG_MOD_RGUI | CG_MOD_RALT));

    /* Repeated calls with the swap on keep returning the swapped view. */
    struct zmk_hid_keyboard_report *again = __wrap_zmk_hid_get_keyboard_report();
    CHECK(again->body.modifiers == (CG_MOD_RGUI | CG_MOD_RALT));

    /* Swap off again: the untouched real report is returned. */
    swap_enabled = false;
    struct zmk_hid_keyboard_report *back = __wrap_zmk_hid_get_keyboard_report();
    CHECK(back == &real_report);
    CHECK(back->body.modifiers == (CG_MOD_RCTL | CG_MOD_RALT));

    /* GUI held while swapping maps back to Ctrl (bidirectional exchange). */
    reset_report(CG_MOD_LGUI);
    swap_enabled = true;
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == CG_MOD_LCTL);

    /*
     * Toggle while a modifier is held: the logical state stays the same, only
     * the view changes. Releasing the same physical key afterwards must still
     * release the (now swapped) bit, i.e. no modifier may stay stuck.
     */
    reset_report(CG_MOD_LCTL); /* Ctrl is physically held */
    swap_enabled = false;
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == CG_MOD_LCTL);
    swap_enabled = true;
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == CG_MOD_LGUI);
    reset_report(0); /* the release lowers ZMK's logical Ctrl bit */
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == 0);
    reset_report(CG_MOD_LGUI); /* a later GUI press maps to Ctrl */
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == CG_MOD_LCTL);

    /* Several modifiers held at once: only Ctrl/GUI bits are exchanged. */
    reset_report(CG_MOD_LCTL | CG_MOD_LSFT | CG_MOD_RCTL | CG_MOD_RALT);
    swap_enabled = true;
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers ==
          (CG_MOD_LGUI | CG_MOD_LSFT | CG_MOD_RGUI | CG_MOD_RALT));
    swap_enabled = false;
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers ==
          (CG_MOD_LCTL | CG_MOD_LSFT | CG_MOD_RCTL | CG_MOD_RALT));

    if (failures != 0) {
        fprintf(stderr, "%d host wrapper test(s) failed\n", failures);
        return 1;
    }

    printf("PASS: cg_toggle HID report wrapper\n");
    return 0;
}

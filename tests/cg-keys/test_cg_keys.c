/*
 * Host tests for the keys the OS-aware behaviors send: trackpad pinch zoom
 * (src/cg_zoom.c) and browser back/forward (src/cg_nav.c).
 *
 * Both real sources are compiled into this file. The keycodes and the
 * APPLY_MODS()/LC()/LA() macros are the pinned ZMK ones, not copies: ZMK's
 * APPLY_MODS(mods, keycode) expands to (mods << 24 | keycode) without
 * parentheses around its arguments, so what an argument expression turns into
 * can only be tested against the real macro.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <string.h>

#include "../../src/cg_zoom.c"
#undef DT_DRV_COMPAT
#include "../../src/cg_nav.c"
#undef DT_DRV_COMPAT
#include "../../src/cg_swipe.c"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* ---- mocked platform ---------------------------------------------------- */

struct host_key_event {
    uint32_t encoded;
    bool pressed;
    int64_t timestamp;
};

static struct host_key_event host_events[8];
static int host_event_count;
static int host_fail_at = -1; /* index of the event that fails, -1 for none */
static bool host_mac_mode;

int raise_zmk_keycode_state_changed_from_encoded(uint32_t encoded, bool pressed,
                                                 int64_t timestamp) {
    if (host_event_count == host_fail_at) {
        host_event_count++;
        return -ENOMEM;
    }
    if (host_event_count < (int)(sizeof(host_events) / sizeof(host_events[0]))) {
        host_events[host_event_count] =
            (struct host_key_event){.encoded = encoded, .pressed = pressed, .timestamp = timestamp};
    }
    host_event_count++;
    return 0;
}

bool cg_toggle_is_enabled(void) { return host_mac_mode; }

static struct cg_zoom_config host_zoom_in = {.direction = CG_ZOOM_IN};
static struct cg_zoom_config host_zoom_out = {.direction = CG_ZOOM_OUT};
static struct cg_zoom_config host_zoom_smart = {.direction = CG_ZOOM_SMART};
static struct cg_nav_config host_nav_back = {.direction = CG_NAV_BACK};
static struct cg_nav_config host_nav_forward = {.direction = CG_NAV_FORWARD};
static struct cg_swipe_config host_swipe_up = {.direction = CG_SWIPE_UP};
static struct cg_swipe_config host_swipe_right = {.direction = CG_SWIPE_RIGHT};
static struct cg_swipe_config host_swipe_down = {.direction = CG_SWIPE_DOWN};
static struct cg_swipe_config host_swipe_left = {.direction = CG_SWIPE_LEFT};
static const struct device host_zoom_in_device = {.config = &host_zoom_in};
static const struct device host_zoom_out_device = {.config = &host_zoom_out};
static const struct device host_zoom_smart_device = {.config = &host_zoom_smart};
static const struct device host_nav_back_device = {.config = &host_nav_back};
static const struct device host_nav_forward_device = {.config = &host_nav_forward};
static const struct device host_swipe_up_device = {.config = &host_swipe_up};
static const struct device host_swipe_right_device = {.config = &host_swipe_right};
static const struct device host_swipe_down_device = {.config = &host_swipe_down};
static const struct device host_swipe_left_device = {.config = &host_swipe_left};

const struct device *zmk_behavior_get_binding(const char *name) {
    if (strcmp(name, "zoom_in") == 0) {
        return &host_zoom_in_device;
    }
    if (strcmp(name, "zoom_out") == 0) {
        return &host_zoom_out_device;
    }
    if (strcmp(name, "zoom_smart") == 0) {
        return &host_zoom_smart_device;
    }
    if (strcmp(name, "nav_back") == 0) {
        return &host_nav_back_device;
    }
    if (strcmp(name, "nav_forward") == 0) {
        return &host_nav_forward_device;
    }
    if (strcmp(name, "swipe_up") == 0) {
        return &host_swipe_up_device;
    }
    if (strcmp(name, "swipe_right") == 0) {
        return &host_swipe_right_device;
    }
    if (strcmp(name, "swipe_down") == 0) {
        return &host_swipe_down_device;
    }
    if (strcmp(name, "swipe_left") == 0) {
        return &host_swipe_left_device;
    }
    return NULL;
}

/* ---- helpers ------------------------------------------------------------ */

#define PRESS_TIME 4242

static void reset(void) {
    memset(host_events, 0, sizeof(host_events));
    host_event_count = 0;
    host_fail_at = -1;
    host_mac_mode = false;
}

static int press(const struct behavior_driver_api *api, const char *behavior) {
    struct zmk_behavior_binding binding = {.behavior_dev = behavior};
    struct zmk_behavior_binding_event event = {.position = 7, .timestamp = PRESS_TIME};
    int rc = api->binding_pressed(&binding, event);
    CHECK(api->binding_released(&binding, event) == ZMK_BEHAVIOR_OPAQUE);
    return rc;
}

/* Event `index` and the one after it are one tap of `encoded`. */
static void check_tap(int index, uint32_t encoded) {
    CHECK(host_events[index].encoded == encoded);
    CHECK(host_events[index].pressed);
    CHECK(host_events[index].timestamp == PRESS_TIME);
    CHECK(host_events[index + 1].encoded == encoded);
    CHECK(!host_events[index + 1].pressed);
    CHECK(host_events[index + 1].timestamp == PRESS_TIME);
}

/* ---- pinch zoom --------------------------------------------------------- */

static void check_zoom(const char *behavior, uint32_t key) {
    reset();
    CHECK(press(&cg_zoom_driver_api, behavior) == 0);
    CHECK(host_event_count == 4);

    /* The marker for the companion app comes first and carries no modifier. */
    check_tap(0, F20);
    CHECK(SELECT_MODS(host_events[0].encoded) == 0);

    /* Then the standard zoom chord: Left Ctrl + the key, nothing else. */
    check_tap(2, LC(key));
    CHECK(SELECT_MODS(host_events[2].encoded) == MOD_LCTL);
    CHECK(STRIP_MODS(host_events[2].encoded) == key);
}

static void test_zoom_in_is_ctrl_equal(void) { check_zoom("zoom_in", EQUAL); }

static void test_zoom_out_is_ctrl_minus(void) { check_zoom("zoom_out", MINUS); }

static void test_zoom_directions_differ(void) {
    uint32_t in, out;

    reset();
    press(&cg_zoom_driver_api, "zoom_in");
    in = host_events[2].encoded;
    reset();
    press(&cg_zoom_driver_api, "zoom_out");
    out = host_events[2].encoded;

    CHECK(in != out);
    CHECK(cg_zoom_standard_keycode(CG_ZOOM_IN) == LC(EQUAL));
    CHECK(cg_zoom_standard_keycode(CG_ZOOM_OUT) == LC(MINUS));
}

/* The chord does not depend on the OS mode: the report-level swap turns the
 * Ctrl into Command for a host whose swap is on. */
static void test_zoom_chord_is_the_same_in_both_modes(void) {
    reset();
    host_mac_mode = true;
    press(&cg_zoom_driver_api, "zoom_out");
    CHECK(host_events[2].encoded == LC(MINUS));
}

/* Smart zoom: the F19 marker alone, no chord (there is no shortcut for it). */
static void test_smart_zoom_is_the_f19_marker_alone(void) {
    reset();
    CHECK(press(&cg_zoom_driver_api, "zoom_smart") == 0);
    CHECK(host_event_count == 2);
    check_tap(0, F19);
    CHECK(SELECT_MODS(host_events[0].encoded) == 0);
    CHECK(F19 != F20);

    reset();
    host_fail_at = 0;
    CHECK(press(&cg_zoom_driver_api, "zoom_smart") == -ENOMEM);
    CHECK(host_event_count == 1);

    CHECK(CG_ZOOM_DIRECTION_FROM_STR("in") == CG_ZOOM_IN);
    CHECK(CG_ZOOM_DIRECTION_FROM_STR("out") == CG_ZOOM_OUT);
    CHECK(CG_ZOOM_DIRECTION_FROM_STR("smart") == CG_ZOOM_SMART);
}

static void test_zoom_errors(void) {
    reset();
    CHECK(press(&cg_zoom_driver_api, "missing") == -ENODEV);
    CHECK(host_event_count == 0);

    /* A failed marker stops the sequence; the chord is not sent on its own. */
    reset();
    host_fail_at = 0;
    CHECK(press(&cg_zoom_driver_api, "zoom_in") == -ENOMEM);
    CHECK(host_event_count == 1);

    reset();
    host_fail_at = 2;
    CHECK(press(&cg_zoom_driver_api, "zoom_in") == -ENOMEM);
    CHECK(host_event_count == 3);

    CHECK(cg_zoom_driver_api.locality == BEHAVIOR_LOCALITY_CENTRAL);
}

/* ---- browser back / forward --------------------------------------------- */

static void check_nav(const char *behavior, bool mac_mode, uint32_t encoded) {
    reset();
    host_mac_mode = mac_mode;
    CHECK(press(&cg_nav_driver_api, behavior) == 0);
    CHECK(host_event_count == 2);
    check_tap(0, encoded);
}

static void test_nav_keys(void) {
    /* macOS mode: Ctrl+[ / Ctrl+], which the swap reports as Command+[ / ]. */
    check_nav("nav_back", true, LC(LEFT_BRACKET));
    check_nav("nav_forward", true, LC(RIGHT_BRACKET));
    /* Windows mode: Alt+Left / Alt+Right. */
    check_nav("nav_back", false, LA(LEFT));
    check_nav("nav_forward", false, LA(RIGHT));

    reset();
    CHECK(press(&cg_nav_driver_api, "missing") == -ENODEV);
    CHECK(host_event_count == 0);
}

static void check_swipe(const char *behavior, bool mac_mode, uint32_t encoded) {
    reset();
    host_mac_mode = mac_mode;
    CHECK(press(&cg_swipe_driver_api, behavior) == 0);
    CHECK(host_event_count == 2);
    check_tap(0, encoded);
}

static void test_swipe_keys(void) {
    /* macOS mode (swap on): LC(LG(arrow)) */
    check_swipe("swipe_up", true, LC(LG(UP)));
    check_swipe("swipe_right", true, LC(LG(RIGHT)));
    check_swipe("swipe_down", true, LC(LG(DOWN)));
    check_swipe("swipe_left", true, LC(LG(LEFT)));

    /* Windows mode (swap off): LG(TAB / RIGHT / D / LEFT) */
    check_swipe("swipe_up", false, LG(TAB));
    check_swipe("swipe_right", false, LG(RIGHT));
    check_swipe("swipe_down", false, LG(D));
    check_swipe("swipe_left", false, LG(LEFT));

    reset();
    CHECK(press(&cg_swipe_driver_api, "missing") == -ENODEV);
    CHECK(host_event_count == 0);
    CHECK(CG_SWIPE_DIRECTION_FROM_STR("up") == CG_SWIPE_UP);
    CHECK(CG_SWIPE_DIRECTION_FROM_STR("right") == CG_SWIPE_RIGHT);
    CHECK(CG_SWIPE_DIRECTION_FROM_STR("down") == CG_SWIPE_DOWN);
    CHECK(CG_SWIPE_DIRECTION_FROM_STR("left") == CG_SWIPE_LEFT);
}

int main(void) {
    test_zoom_in_is_ctrl_equal();
    test_zoom_out_is_ctrl_minus();
    test_zoom_directions_differ();
    test_zoom_chord_is_the_same_in_both_modes();
    test_smart_zoom_is_the_f19_marker_alone();
    test_zoom_errors();
    test_nav_keys();
    test_swipe_keys();

    if (failures != 0) {
        fprintf(stderr, "%d cg-keys check(s) failed\n", failures);
        return 1;
    }

    printf("PASS: pinch zoom, browser navigation, and 3-finger swipe keys (real C, real ZMK key macros)\n");
    return 0;
}

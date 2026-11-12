/* SPDX-License-Identifier: MIT */
/*
 * Execute the production resolver, including its listener and capture/replay
 * queue. Only Zephyr scheduling, event transport, child bindings and HID/layer
 * sinks are mocked. No tap/hold decision algorithm is implemented here.
 */
#include "host_platform.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Upstream ZMK uses signed positions and unused driver parameters. Keep those
 * warnings local to the real source; the harness itself remains warning-clean. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#ifdef HOLD_TAP_SOURCE
#include HOLD_TAP_SOURCE
#else
#include "../../src/behavior_hold_tap_qmk.c"
#endif
#pragma GCC diagnostic pop

enum position {
    MT_GUI_BSPC,
    MT_CTRL_DELETE,
    LT_SPACE,
    PLAIN_A,
    PLAIN_SHIFT,
    PLAIN_B,
    LT_QUICK_ENTER,
    POSITION_COUNT,
};
enum keycode {
    KEY_A = 0x04,
    KEY_B = 0x05,
    KEY_ENTER = 0x28,
    KEY_BSPC = 0x2a,
    KEY_SPACE = 0x2c,
    KEY_DELETE = 0x4c,
    KEY_CTRL = 0xe0,
    KEY_SHIFT = 0xe1,
    KEY_GUI = 0xe3,
};

/* Same values as the devicetree nodes in the shipped firmware:
 *   mt: hold-preferred, 200 ms, quick-tap-ms = 200 (config/toucan.keymap)
 *   lt: tap-preferred, 200 ms, quick tap disabled (upstream default)
 * lt-quick is not in the firmware; it checks that a Layer-Tap would behave the
 * same way if `quick-tap-ms` were set on it too. Not const: the differential
 * run disables quick tap on every fixture. */
static struct behavior_hold_tap_config mt_config = {
    .tapping_term_ms = 200,
    .quick_tap_ms = 200,
    .require_prior_idle_ms = -1,
    .flavor = FLAVOR_HOLD_PREFERRED,
    .hold_behavior_dev = "kp",
    .tap_behavior_dev = "kp",
};
static struct behavior_hold_tap_config lt_config = {
    .tapping_term_ms = 200,
    .quick_tap_ms = -1,
    .require_prior_idle_ms = -1,
    .flavor = FLAVOR_TAP_PREFERRED,
    .hold_behavior_dev = "mo",
    .tap_behavior_dev = "kp",
};
static struct behavior_hold_tap_config lt_quick_config = {
    .tapping_term_ms = 200,
    .quick_tap_ms = 200,
    .require_prior_idle_ms = -1,
    .flavor = FLAVOR_TAP_PREFERRED,
    .hold_behavior_dev = "mo",
    .tap_behavior_dev = "kp",
};
static const struct device mt_device = {.config = &mt_config};
static const struct device lt_device = {.config = &lt_config};
static const struct device lt_quick_device = {.config = &lt_quick_config};
static struct zmk_behavior_binding keymap[POSITION_COUNT] = {
    [MT_GUI_BSPC] = {"mt", KEY_GUI, KEY_BSPC},
    [MT_CTRL_DELETE] = {"mt", KEY_CTRL, KEY_DELETE},
    [LT_SPACE] = {"lt", 1, KEY_SPACE},
    [PLAIN_A] = {"kp", KEY_A, 0},
    [PLAIN_SHIFT] = {"kp", KEY_SHIFT, 0},
    [PLAIN_B] = {"kp", KEY_B, 0},
    [LT_QUICK_ENTER] = {"lt-quick", 2, KEY_ENTER},
};

const struct zmk_event_type host_position_event_type = {"position_state_changed"};
const struct zmk_event_type host_keycode_event_type = {"keycode_state_changed"};

struct observed_event {
    char kind; /* K = delivered HID key, L = momentary layer child binding */
    uint32_t code;
    bool pressed;
    int64_t timestamp;
    int64_t delivered_at;
};
static struct observed_event observed[512];
static size_t observed_count;
static bool keys_held[256];
static bool layers_held[8];
static bool physical_held[POSITION_COUNT];
static bool keymap_held[POSITION_COUNT];
static struct k_work_delayable *scheduled[CONFIG_ZMK_BEHAVIOR_HOLD_TAP_MAX_HELD];
static size_t scheduled_count;
static int64_t now;
static size_t position_listener_calls, keycode_listener_calls, replay_calls;
static size_t log_errors;
static const char *test_name;

static const char *code_name(char kind, uint32_t code) {
    if (kind == 'L') {
        return code == 1 ? "LAYER1" : code == 2 ? "LAYER2" : "UNKNOWN_LAYER";
    }
    switch (code) {
    case KEY_A: return "A";
    case KEY_B: return "B";
    case KEY_ENTER: return "ENTER";
    case KEY_BSPC: return "BSPC";
    case KEY_SPACE: return "SPACE";
    case KEY_DELETE: return "DELETE";
    case KEY_CTRL: return "CTRL";
    case KEY_SHIFT: return "SHIFT";
    case KEY_GUI: return "GUI";
    default: return "UNKNOWN_KEY";
    }
}

static void fail(const char *file, int line, const char *format, ...) {
    fprintf(stderr, "FAIL %s at %s:%d (uptime=%" PRId64 "): ", test_name, file, line, now);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    for (size_t i = 0; i < observed_count; i++) {
        const struct observed_event *event = &observed[i];
        fprintf(stderr, "  [%zu] %s%c event=%" PRId64 " delivered=%" PRId64 "\n", i,
                code_name(event->kind, event->code), event->pressed ? '+' : '-',
                event->timestamp, event->delivered_at);
    }
    fprintf(stderr, "  listener calls: position=%zu keycode=%zu replay=%zu errors=%zu\n",
            position_listener_calls, keycode_listener_calls, replay_calls, log_errors);
    for (size_t i = 0; i < ARRAY_SIZE(active_hold_taps); i++) {
        if (active_hold_taps[i].position != ZMK_BHV_HOLD_TAP_POSITION_NOT_USED) {
            fprintf(stderr, "  active[%zu]: pos=%d status=%s stamp=%" PRId64 "\n", i,
                    active_hold_taps[i].position, status_str(active_hold_taps[i].status),
                    active_hold_taps[i].timestamp);
        }
    }
    exit(EXIT_FAILURE);
}
#define CHECK(condition) do { \
    if (!(condition)) fail(__FILE__, __LINE__, "%s", #condition); \
} while (0)
#define CHECK_EQ(actual, expected) do { \
    int64_t actual_value = (int64_t)(actual); \
    int64_t expected_value = (int64_t)(expected); \
    if (actual_value != expected_value) \
        fail(__FILE__, __LINE__, "%s=%" PRId64 ", expected %s=%" PRId64, \
             #actual, actual_value, #expected, expected_value); \
} while (0)

void host_log(bool error, const char *format, ...) {
    if (error) log_errors++;
    if (!error && getenv("HOLD_TAP_TRACE") == NULL) return;
    fprintf(stderr, "  resolver%s @%" PRId64 ": ", error ? " ERROR" : "", now);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
}

static void record_event(char kind, uint32_t code, bool pressed, int64_t timestamp) {
    CHECK(observed_count < ARRAY_SIZE(observed));
    observed[observed_count++] = (struct observed_event){kind, code, pressed, timestamp, now};
}

static void expect_trace_at(const char *expected, const char *file, int line) {
    char actual[8192] = {0};
    size_t length = 0;
    for (size_t i = 0; i < observed_count; i++) {
        int written = snprintf(actual + length, sizeof(actual) - length, "%s%s%c", i ? " " : "",
                               code_name(observed[i].kind, observed[i].code),
                               observed[i].pressed ? '+' : '-');
        CHECK(written >= 0 && (size_t)written < sizeof(actual) - length);
        length += (size_t)written;
    }
    if (strcmp(actual, expected) != 0) {
        fail(file, line, "trace '%s', expected '%s'", actual, expected);
    }
}
#define EXPECT_TRACE(expected) expect_trace_at(expected, __FILE__, __LINE__)

/* Zephyr model: scheduling never invokes the handler inline, even for zero or
 * overdue delays. Tests choose scheduler boundaries explicitly. */
int64_t k_uptime_get(void) { return now; }
void k_work_init_delayable(struct k_work_delayable *work, void (*handler)(struct k_work *)) {
    CHECK(scheduled_count < ARRAY_SIZE(scheduled));
    *work = (struct k_work_delayable){.work = {.handler = handler}};
    scheduled[scheduled_count++] = work;
}
int k_work_schedule(struct k_work_delayable *work, k_timeout_t delay) {
    if (work->pending || work->queued) return 0;
    work->due = now + MAX(delay, 0);
    work->pending = true;
    return 1;
}
int k_work_cancel_delayable(struct k_work_delayable *work) {
    /* Zephyr removes queued/delayed work and returns the remaining busy bits,
     * not -EINPROGRESS. Input and HT timers share the system workqueue. */
    work->pending = false;
    work->queued = false;
    return work->running ? K_WORK_RUNNING | K_WORK_CANCELING : 0;
}
static void advance_to(int64_t target) {
    CHECK(target >= now);
    size_t iterations = 0;
    for (;;) {
        struct k_work_delayable *next = NULL;
        for (size_t i = 0; i < scheduled_count; i++) {
            if ((scheduled[i]->pending || scheduled[i]->queued) &&
                scheduled[i]->due <= MAX(now, target) &&
                (next == NULL || scheduled[i]->due < next->due)) {
                next = scheduled[i];
            }
        }
        if (next == NULL) break;
        CHECK(++iterations < 1000);
        now = MAX(now, next->due);
        next->pending = false;
        next->queued = false;
        next->running = true;
        next->work.handler(&next->work);
        next->running = false;
    }
    now = MAX(now, target); /* A handler's k_msleep may have advanced time. */
}
void k_msleep(int32_t ms) {
    CHECK(ms >= 0);
    /* Sleeping in an input/timer callback does not run another callback on
     * the same system workqueue recursively. Drain only after it returns. */
    now += ms;
}
/* Deliberately model a stalled workqueue/input backlog. Original event stamps
 * stay unchanged while processing uptime advances. No inline timer shortcuts. */
static void pause_work_until(int64_t target) {
    CHECK(target >= now);
    now = target;
}
static void queue_due_work_without_running(int64_t target) {
    pause_work_until(target);
    for (size_t i = 0; i < scheduled_count; i++) {
        if (scheduled[i]->pending && scheduled[i]->due <= now) {
            scheduled[i]->pending = false;
            scheduled[i]->queued = true;
        }
    }
}

static int dispatch_event(zmk_event_t *event);
const struct device *zmk_behavior_get_binding(const char *name) {
    if (strcmp(name, "mt") == 0) return &mt_device;
    if (strcmp(name, "lt") == 0) return &lt_device;
    if (strcmp(name, "lt-quick") == 0) return &lt_quick_device;
    fail(__FILE__, __LINE__, "unexpected device '%s'", name);
    return NULL;
}
int zmk_behavior_invoke_binding(struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed) {
    if (strcmp(binding->behavior_dev, "kp") == 0) {
        /* Equivalent child behavior surface to &kp: emit keycode events back
         * through the same real listener, not directly into the held-state sink. */
        struct zmk_keycode_state_changed_event key_event = {
            .header = {.event = &host_keycode_event_type},
            .data = {.usage_page = HID_USAGE_KEY, .keycode = binding->param1,
                     .state = pressed, .timestamp = event.timestamp},
        };
        return dispatch_event(&key_event.header);
    }
    if (strcmp(binding->behavior_dev, "mo") == 0) {
        CHECK(binding->param1 < ARRAY_SIZE(layers_held));
        CHECK(layers_held[binding->param1] != pressed);
        layers_held[binding->param1] = pressed;
        record_event('L', binding->param1, pressed, event.timestamp);
        return 0;
    }
    return pressed ? behavior_hold_tap_driver_api.binding_pressed(binding, event)
                   : behavior_hold_tap_driver_api.binding_released(binding, event);
}
static int dispatch_event(zmk_event_t *event) {
    if (as_zmk_position_state_changed(event)) position_listener_calls++;
    if (as_zmk_keycode_state_changed(event)) keycode_listener_calls++;
    event->last_listener_index = 0;
    int result = behavior_hold_tap_listener(event);
    if (result == ZMK_EV_EVENT_CAPTURED || result == ZMK_EV_EVENT_HANDLED) return 0;
    CHECK_EQ(result, ZMK_EV_EVENT_BUBBLE);
    event->last_listener_index = 1;
    if (as_zmk_position_state_changed(event)) {
        /* The fake keymap runs ONLY after the real listener bubbles this event. */
        struct zmk_position_state_changed position = *as_zmk_position_state_changed(event);
        CHECK(position.position < POSITION_COUNT);
        CHECK(keymap_held[position.position] != position.state);
        keymap_held[position.position] = position.state;
        struct zmk_behavior_binding_event binding_event = {
            .position = position.position, .timestamp = position.timestamp,
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
            .source = position.source,
#endif
        };
        CHECK_EQ(zmk_behavior_invoke_binding(&keymap[position.position], binding_event,
                                            position.state), 0);
    } else if (as_zmk_keycode_state_changed(event)) {
        struct zmk_keycode_state_changed key = *as_zmk_keycode_state_changed(event);
        CHECK_EQ(key.usage_page, HID_USAGE_KEY);
        CHECK(key.keycode < ARRAY_SIZE(keys_held));
        CHECK(keys_held[key.keycode] != key.state);
        keys_held[key.keycode] = key.state;
        record_event('K', key.keycode, key.state, key.timestamp);
    } else {
        fail(__FILE__, __LINE__, "unexpected event type");
    }
    return 0;
}
int zmk_event_manager_raise_at(zmk_event_t *event, const struct zmk_listener *listener) {
    CHECK(listener == &zmk_listener_behavior_hold_tap);
    replay_calls++;
    /* Raise AT, not AFTER: recapture by a second undecided HT is intentional. */
    return dispatch_event(event);
}
static void raw_position(enum position position, bool pressed, int64_t timestamp) {
    CHECK(position < POSITION_COUNT);
    CHECK(timestamp <= now);
    CHECK(physical_held[position] != pressed);
    physical_held[position] = pressed;
    struct zmk_position_state_changed_event event = {
        .header = {.event = &host_position_event_type},
        .data = {.source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL, .position = position,
                 .state = pressed, .timestamp = timestamp},
    };
    CHECK_EQ(dispatch_event(&event.header), 0);
}
static void position_at(enum position position, bool pressed, int64_t timestamp) {
    advance_to(timestamp);
    raw_position(position, pressed, timestamp);
}
static void tap_at(enum position position, int64_t down, int64_t up) {
    position_at(position, true, down);
    position_at(position, false, up);
}

static void ordinary_tap(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    advance_to(1100);
    EXPECT_TRACE("");
    CHECK(!keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1180);
    EXPECT_TRACE("BSPC+ BSPC-");
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
}
static void isolated_hold(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    advance_to(1199);
    EXPECT_TRACE("");
    advance_to(1200);
    EXPECT_TRACE("GUI+");
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    advance_to(2400);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    EXPECT_TRACE("GUI+");
    position_at(MT_GUI_BSPC, false, 2450);
    EXPECT_TRACE("GUI+ GUI-");
}
static void repeat_gap_case(int gap, bool expect_quick) {
    /* First tap lasts 180ms: a 199ms release gap is 379ms press-to-press. */
    tap_at(MT_GUI_BSPC, 1000, 1180);
    int64_t second_down = 1180 + gap;
    position_at(MT_GUI_BSPC, true, second_down);
    if (expect_quick) {
        CHECK(keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
        EXPECT_TRACE("BSPC+ BSPC- BSPC+");
    } else {
        CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
        EXPECT_TRACE("BSPC+ BSPC-");
    }
    advance_to(second_down + 199);
    CHECK_EQ(keys_held[KEY_BSPC], expect_quick);
    CHECK(!keys_held[KEY_GUI]);
    advance_to(second_down + 200);
    CHECK_EQ(keys_held[KEY_BSPC], expect_quick);
    CHECK_EQ(keys_held[KEY_GUI], !expect_quick);
    advance_to(second_down + 1200);
    CHECK_EQ(keys_held[KEY_BSPC], expect_quick);
    CHECK_EQ(keys_held[KEY_GUI], !expect_quick);
    /* No repeat key events are synthesized: the tap HID key stays held. */
    CHECK_EQ(observed_count, 3);
    position_at(MT_GUI_BSPC, false, second_down + 1250);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    EXPECT_TRACE(expect_quick ? "BSPC+ BSPC- BSPC+ BSPC-" : "BSPC+ BSPC- GUI+ GUI-");
    advance_to(second_down + 2500);
    CHECK_EQ(observed_count, 4);
}
static void repeat_long_hold_release_stops(void) { repeat_gap_case(150, true); }
static void gap_199(void) { repeat_gap_case(199, true); }
static void gap_200(void) { repeat_gap_case(200, false); }
static void gap_201(void) { repeat_gap_case(201, false); }
static void gap_zero(void) { repeat_gap_case(0, true); }
static void fast_repeated_taps(void) {
    tap_at(MT_GUI_BSPC, 1000, 1050);
    position_at(MT_GUI_BSPC, true, 1100);
    CHECK(keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1150);
    position_at(MT_GUI_BSPC, true, 1250);
    CHECK(keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1300);
    position_at(MT_GUI_BSPC, true, 1450);
    CHECK(keys_held[KEY_BSPC]);
    advance_to(2700);
    CHECK(keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    CHECK_EQ(observed_count, 7);
    position_at(MT_GUI_BSPC, false, 2750);
    EXPECT_TRACE("BSPC+ BSPC- BSPC+ BSPC- BSPC+ BSPC- BSPC+ BSPC-");
}
static void long_repeat_does_not_rearm(void) {
    tap_at(MT_GUI_BSPC, 1000, 1050);
    position_at(MT_GUI_BSPC, true, 1100);
    advance_to(2400);
    CHECK(keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 2450);
    position_at(MT_GUI_BSPC, true, 2500);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(2700);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 2800);
    EXPECT_TRACE("BSPC+ BSPC- BSPC+ BSPC- GUI+ GUI-");
}
static void intervening_case(enum position other, uint32_t other_key) {
    tap_at(MT_GUI_BSPC, 1000, 1050);
    position_at(other, true, 1100);
    CHECK(keys_held[other_key]);
    position_at(other, false, 1120);
    position_at(MT_GUI_BSPC, true, 1150);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    CHECK_EQ(observed_count, 4);
    advance_to(1350);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1400);
    CHECK_EQ(observed_count, 6);
}
static void intervening_key(void) {
    intervening_case(PLAIN_A, KEY_A);
    EXPECT_TRACE("BSPC+ BSPC- A+ A- GUI+ GUI-");
}
static void intervening_modifier(void) {
    intervening_case(PLAIN_SHIFT, KEY_SHIFT);
    EXPECT_TRACE("BSPC+ BSPC- SHIFT+ SHIFT- GUI+ GUI-");
}
/* Mod-Tap stays hold-preferred: another key inside the tapping term selects the
 * modifier at once, so Cmd+key chords do not have to wait 200 ms. */
static void mt_chord_is_hold_preferred(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    position_at(PLAIN_A, true, 1030);
    EXPECT_TRACE("GUI+ A+");
    CHECK_EQ(observed[0].delivered_at, 1030);
    position_at(PLAIN_A, false, 1060);
    position_at(MT_GUI_BSPC, false, 1090);
    EXPECT_TRACE("GUI+ A+ A- GUI-");
}
/* A press that became the modifier does not arm the repeat. */
static void chord_then_repress_not_quick(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    tap_at(PLAIN_A, 1020, 1040);
    position_at(MT_GUI_BSPC, false, 1050);
    EXPECT_TRACE("GUI+ A+ A- GUI-");
    position_at(MT_GUI_BSPC, true, 1100);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(1300);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1400);
    EXPECT_TRACE("GUI+ A+ A- GUI- GUI+ GUI-");
}
static void hold_then_repress_not_quick(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    advance_to(1300);
    CHECK(keys_held[KEY_GUI]);
    position_at(MT_GUI_BSPC, false, 1300);
    position_at(MT_GUI_BSPC, true, 1350);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(1550);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1600);
    EXPECT_TRACE("GUI+ GUI- GUI+ GUI-");
}
/* A release that arrives late but is stamped inside the tapping term, after the
 * timer already chose the modifier, is a hold and must not arm the repeat. */
static void late_hold_release_not_quick(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    advance_to(1200);
    EXPECT_TRACE("GUI+");
    raw_position(MT_GUI_BSPC, false, 1150);
    EXPECT_TRACE("GUI+ GUI-");
    position_at(MT_GUI_BSPC, true, 1250);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(1450);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1500);
    EXPECT_TRACE("GUI+ GUI- GUI+ GUI-");
}
/* The repeat belongs to the key that was tapped, not to any Mod-Tap, and a
 * different key pressed in between cancels it. */
static void different_mt_not_quick(void) {
    tap_at(MT_GUI_BSPC, 1000, 1050);
    position_at(MT_CTRL_DELETE, true, 1060);
    CHECK(!keys_held[KEY_DELETE] && !keys_held[KEY_CTRL]);
    position_at(MT_CTRL_DELETE, false, 1100);
    EXPECT_TRACE("BSPC+ BSPC- DELETE+ DELETE-");
    position_at(MT_GUI_BSPC, true, 1150); /* 100 ms after its own release. */
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(1350);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1400);
    EXPECT_TRACE("BSPC+ BSPC- DELETE+ DELETE- GUI+ GUI-");
}
/* tap-preferred lets a tap win although another key was pressed inside it.
 * Such an interrupted tap must not arm the repeat (QMK: tap.interrupted). */
static void interrupted_tap_case(enum position other) {
    position_at(LT_QUICK_ENTER, true, 1000);
    tap_at(other, 1020, 1040);
    EXPECT_TRACE("");
    CHECK(!keymap_held[other]); /* Both events really were captured. */
    position_at(LT_QUICK_ENTER, false, 1050);
    CHECK(replay_calls >= 2);
    CHECK_EQ(observed_count, 4);
    position_at(LT_QUICK_ENTER, true, 1100);
    CHECK(!keys_held[KEY_ENTER] && !layers_held[2]);
    advance_to(1300);
    CHECK(layers_held[2] && !keys_held[KEY_ENTER]);
    position_at(LT_QUICK_ENTER, false, 1400);
}
static void interrupted_tap_key(void) {
    interrupted_tap_case(PLAIN_A);
    EXPECT_TRACE("ENTER+ A+ A- ENTER- LAYER2+ LAYER2-");
}
static void interrupted_tap_modifier(void) {
    interrupted_tap_case(PLAIN_SHIFT);
    EXPECT_TRACE("ENTER+ SHIFT+ SHIFT- ENTER- LAYER2+ LAYER2-");
}
/* Setting quick-tap-ms on a Layer-Tap gives it the same release-based repeat. */
static void lt_quick_repeat(void) {
    tap_at(LT_QUICK_ENTER, 1000, 1180);
    position_at(LT_QUICK_ENTER, true, 1379); /* 199 ms after release, 379 after press. */
    CHECK(keys_held[KEY_ENTER] && !layers_held[2]);
    advance_to(2600);
    CHECK(keys_held[KEY_ENTER] && !layers_held[2]);
    position_at(LT_QUICK_ENTER, false, 2650);
    EXPECT_TRACE("ENTER+ ENTER- ENTER+ ENTER-");
}

/* Another Mod-Tap held as a modifier, or released between the two presses,
 * neither blocks nor erases the repeat of the tapped key. */
static void prior_mt_release_keeps_repeat(enum position prior, enum position repeat,
                                         bool inside_term) {
    position_at(prior, true, 1000);
    if (inside_term) {
        tap_at(repeat, 1020, 1070); /* prior becomes the modifier at 1020. */
        position_at(prior, false, 1100);
    } else {
        tap_at(repeat, 1300, 1350);
        CHECK(keys_held[keymap[prior].param1]);
        position_at(prior, false, 1400);
    }
    CHECK_EQ(observed_count, 4);
    int64_t second_down = inside_term ? 1150 : 1450;
    position_at(repeat, true, second_down);
    CHECK(keys_held[keymap[repeat].param2]);
    CHECK(!keys_held[keymap[repeat].param1]);
    CHECK_EQ(observed_count, 5);
    CHECK_EQ(observed[4].delivered_at, second_down);
    advance_to(second_down + 1200);
    CHECK(keys_held[keymap[repeat].param2]);
    CHECK(!keys_held[keymap[repeat].param1]);
    CHECK_EQ(observed_count, 5);
    position_at(repeat, false, second_down + 1250);
    CHECK(!keys_held[keymap[repeat].param2]);
    CHECK_EQ(observed_count, 6);
}
static void other_mt_hold_release_keeps_delete_repeat(void) {
    prior_mt_release_keeps_repeat(MT_GUI_BSPC, MT_CTRL_DELETE, false);
    EXPECT_TRACE("GUI+ DELETE+ DELETE- GUI- DELETE+ DELETE-");
}
static void other_mt_hold_release_keeps_bspc_repeat(void) {
    prior_mt_release_keeps_repeat(MT_CTRL_DELETE, MT_GUI_BSPC, false);
    EXPECT_TRACE("CTRL+ BSPC+ BSPC- CTRL- BSPC+ BSPC-");
}
static void other_mt_chord_release_keeps_delete_repeat(void) {
    prior_mt_release_keeps_repeat(MT_GUI_BSPC, MT_CTRL_DELETE, true);
    EXPECT_TRACE("GUI+ DELETE+ DELETE- GUI- DELETE+ DELETE-");
}
static void other_mt_chord_release_keeps_bspc_repeat(void) {
    prior_mt_release_keeps_repeat(MT_CTRL_DELETE, MT_GUI_BSPC, true);
    EXPECT_TRACE("CTRL+ BSPC+ BSPC- CTRL- BSPC+ BSPC-");
}

/* Mod-Tap and Layer-Tap share one resolver and one capture queue. */
static void mt_then_lt_overlap(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    position_at(LT_SPACE, true, 1030); /* hold-preferred: GUI now. */
    EXPECT_TRACE("GUI+");
    position_at(MT_GUI_BSPC, false, 1070);
    position_at(LT_SPACE, false, 1100);
    CHECK_EQ(observed_count, 4);
    CHECK(!keys_held[KEY_GUI] && !keys_held[KEY_SPACE] && !layers_held[1]);
}
static void lt_then_mt_inner_tap(void) {
    position_at(LT_SPACE, true, 1000);
    tap_at(MT_GUI_BSPC, 1030, 1070);
    EXPECT_TRACE("");
    position_at(LT_SPACE, false, 1100);
    EXPECT_TRACE("SPACE+ BSPC+ BSPC- SPACE-");
    CHECK(replay_calls >= 2);
}
static void lt_hold_then_mt_tap_repeat(void) {
    position_at(LT_SPACE, true, 1000);
    advance_to(1200);
    CHECK(layers_held[1]);
    tap_at(MT_GUI_BSPC, 1300, 1350);
    position_at(MT_GUI_BSPC, true, 1400);
    CHECK(keys_held[KEY_BSPC] && layers_held[1]);
    advance_to(2600);
    CHECK(keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    position_at(MT_GUI_BSPC, false, 2650);
    position_at(LT_SPACE, false, 2700);
    EXPECT_TRACE("LAYER1+ BSPC+ BSPC- BSPC+ BSPC- LAYER1-");
}

/* Decisions use the event timestamps, not the time the handler ran. */
static void delayed_release_quick(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    pause_work_until(1250);
    raw_position(MT_GUI_BSPC, false, 1050);
    EXPECT_TRACE("BSPC+ BSPC-");
    pause_work_until(1500);
    raw_position(MT_GUI_BSPC, true, 1249); /* 199ms event gap, not handler uptime. */
    CHECK(keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(2700);
    CHECK(keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    position_at(MT_GUI_BSPC, false, 2750);
    EXPECT_TRACE("BSPC+ BSPC- BSPC+ BSPC-");
}
static void delayed_release_expired(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    pause_work_until(1300);
    raw_position(MT_GUI_BSPC, false, 1050);
    raw_position(MT_GUI_BSPC, true, 1251); /* 201ms, despite same handler uptime. */
    EXPECT_TRACE("BSPC+ BSPC-");
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    advance_to(1450);
    CHECK(!keys_held[KEY_GUI]);
    advance_to(1451);
    CHECK(keys_held[KEY_GUI]);
    CHECK_EQ(observed[2].delivered_at, 1451);
    position_at(MT_GUI_BSPC, false, 1600);
    EXPECT_TRACE("BSPC+ BSPC- GUI+ GUI-");
}
static void delayed_short_press(void) {
    pause_work_until(5000);
    raw_position(MT_GUI_BSPC, true, 1000);
    EXPECT_TRACE(""); /* Overdue scheduled work must not run inline. */
    raw_position(MT_GUI_BSPC, false, 1100);
    EXPECT_TRACE("BSPC+ BSPC-");
    advance_to(6000);
    EXPECT_TRACE("BSPC+ BSPC-");
}
static void delayed_long_press(void) {
    pause_work_until(5000);
    raw_position(MT_GUI_BSPC, true, 1000);
    EXPECT_TRACE("");
    raw_position(MT_GUI_BSPC, false, 1300);
    EXPECT_TRACE("GUI+ GUI-"); /* Release event supplies the elapsed term. */
    advance_to(6000);
    EXPECT_TRACE("GUI+ GUI-");
}
/* Upstream boundary, unchanged: a release exactly at the tapping term is still
 * a tap when the timer has not run; one millisecond later it is the hold. */
static void release_boundary_without_timer(int duration, bool tap) {
    position_at(MT_GUI_BSPC, true, 1000);
    pause_work_until(1500);
    raw_position(MT_GUI_BSPC, false, 1000 + duration);
    EXPECT_TRACE(tap ? "BSPC+ BSPC-" : "GUI+ GUI-");
    advance_to(2000);
    CHECK_EQ(observed_count, 2);
}
static void first_release_199(void) { release_boundary_without_timer(199, true); }
static void first_release_200(void) { release_boundary_without_timer(200, true); }
static void first_release_201(void) { release_boundary_without_timer(201, false); }
/* A tap that only just made it (released at the term) does not arm the repeat:
 * like QMK, the first tap has to be shorter than the tapping term. */
static void boundary_tap_does_not_arm(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    pause_work_until(1210);
    raw_position(MT_GUI_BSPC, false, 1200);
    EXPECT_TRACE("BSPC+ BSPC-");
    position_at(MT_GUI_BSPC, true, 1250);
    CHECK(!keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1300);
    EXPECT_TRACE("BSPC+ BSPC- BSPC+ BSPC-");
}
static void buffered_mt_case(int gap, bool quick) {
    position_at(LT_SPACE, true, 1000);
    tap_at(MT_GUI_BSPC, 1020, 1070);
    EXPECT_TRACE("");
    CHECK(!keymap_held[MT_GUI_BSPC]);
    position_at(LT_SPACE, false, 1100);
    EXPECT_TRACE("SPACE+ BSPC+ BSPC- SPACE-");
    CHECK(replay_calls >= 2);
    int64_t second_down = 1070 + gap;
    position_at(MT_GUI_BSPC, true, second_down);
    CHECK_EQ(keys_held[KEY_BSPC], quick);
    CHECK(!keys_held[KEY_GUI]);
    advance_to(second_down + 1200);
    CHECK_EQ(keys_held[KEY_BSPC], quick);
    CHECK_EQ(keys_held[KEY_GUI], !quick);
    position_at(MT_GUI_BSPC, false, second_down + 1250);
    EXPECT_TRACE(quick ? "SPACE+ BSPC+ BSPC- SPACE- BSPC+ BSPC-"
                       : "SPACE+ BSPC+ BSPC- SPACE- GUI+ GUI-");
}
static void buffered_mt_repeat_199(void) { buffered_mt_case(199, true); }
static void buffered_mt_expired_201(void) { buffered_mt_case(201, false); }

static void normal_key_held(void) {
    position_at(PLAIN_A, true, 900);
    CHECK(keys_held[KEY_A]);
    tap_at(MT_GUI_BSPC, 1000, 1050);
    CHECK(keys_held[KEY_A]);
    position_at(MT_GUI_BSPC, true, 1100);
    CHECK(keys_held[KEY_A] && keys_held[KEY_BSPC]);
    advance_to(2400);
    CHECK(keys_held[KEY_A] && keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    position_at(MT_GUI_BSPC, false, 2450);
    CHECK(keys_held[KEY_A] && !keys_held[KEY_BSPC]);
    position_at(PLAIN_A, false, 2500);
    EXPECT_TRACE("A+ BSPC+ BSPC- BSPC+ BSPC- A-");
}
static void other_key_during_repeat(void) {
    tap_at(MT_GUI_BSPC, 1000, 1050);
    position_at(MT_GUI_BSPC, true, 1100);
    position_at(PLAIN_A, true, 1150);
    CHECK(keys_held[KEY_A] && keys_held[KEY_BSPC]);
    position_at(PLAIN_A, false, 1200);
    advance_to(2400);
    CHECK(keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    position_at(MT_GUI_BSPC, false, 2450);
    EXPECT_TRACE("BSPC+ BSPC- BSPC+ A+ A- BSPC-");
}
/* A short repeat press during which another key went down does not chain. */
static void interrupted_repeat_does_not_rearm(void) {
    tap_at(MT_GUI_BSPC, 1000, 1050);
    position_at(MT_GUI_BSPC, true, 1100);
    tap_at(PLAIN_A, 1120, 1140);
    position_at(MT_GUI_BSPC, false, 1160);
    position_at(MT_GUI_BSPC, true, 1200);
    CHECK(!keys_held[KEY_BSPC] && !keys_held[KEY_GUI]);
    position_at(MT_GUI_BSPC, false, 1260);
    EXPECT_TRACE("BSPC+ BSPC- BSPC+ A+ A- BSPC- BSPC+ BSPC-");
}
static void stock_lt_tap_no_quick(void) {
    tap_at(LT_SPACE, 1000, 1050);
    position_at(LT_SPACE, true, 1100);
    EXPECT_TRACE("SPACE+ SPACE-");
    CHECK(!keys_held[KEY_SPACE] && !layers_held[1]);
    advance_to(1299);
    CHECK(!layers_held[1]);
    advance_to(1300);
    CHECK(layers_held[1] && !keys_held[KEY_SPACE]);
    position_at(LT_SPACE, false, 1400);
    EXPECT_TRACE("SPACE+ SPACE- LAYER1+ LAYER1-");
}
static void stock_lt_exact_timer(void) {
    position_at(LT_SPACE, true, 1000);
    advance_to(1199);
    CHECK(!layers_held[1]);
    EXPECT_TRACE("");
    advance_to(1200);
    CHECK(layers_held[1] && !keys_held[KEY_SPACE]);
    EXPECT_TRACE("LAYER1+");
    position_at(LT_SPACE, false, 1201);
    EXPECT_TRACE("LAYER1+ LAYER1-");
}
static void modifier_keycode_capture_replay(void) {
    position_at(PLAIN_SHIFT, true, 900);
    position_at(MT_GUI_BSPC, true, 1000);
    position_at(PLAIN_SHIFT, false, 1050);
    /* Position release bubbles; its child modifier release is captured. */
    CHECK(!keymap_held[PLAIN_SHIFT] && keys_held[KEY_SHIFT]);
    EXPECT_TRACE("SHIFT+");
    CHECK_EQ(captured_events[0].tag, ET_CODE_CHANGED);
    position_at(MT_GUI_BSPC, false, 1100);
    CHECK(!keys_held[KEY_SHIFT]);
    CHECK_EQ(replay_calls, 1);
    EXPECT_TRACE("SHIFT+ BSPC+ SHIFT- BSPC-");
}
static void timer_cancel_queued(void) {
    position_at(MT_GUI_BSPC, true, 1000);
    queue_due_work_without_running(1250);
    struct active_hold_tap *active = find_hold_tap(MT_GUI_BSPC);
    CHECK(active != NULL && active->work.queued && !active->work.pending);
    raw_position(MT_GUI_BSPC, false, 1050);
    EXPECT_TRACE("BSPC+ BSPC-");
    CHECK(find_hold_tap(MT_GUI_BSPC) == NULL);
    CHECK(!active->work.queued && !active->work.pending && !active->work_is_cancelled);
    advance_to(1250);
    CHECK(find_hold_tap(MT_GUI_BSPC) == NULL);
    EXPECT_TRACE("BSPC+ BSPC-");
    /* The cancelled slot can safely be reused, with no stale timer release. */
    position_at(MT_GUI_BSPC, true, 1300);
    advance_to(1500);
    CHECK(keys_held[KEY_GUI] && !keys_held[KEY_BSPC]);
    position_at(MT_GUI_BSPC, false, 1600);
    EXPECT_TRACE("BSPC+ BSPC- GUI+ GUI-");
}

/* Random input for two purposes. With HOLD_TAP_FUZZ_QUICK=0 every fixture has
 * quick tap disabled and the printed trace is compared with the one produced
 * by pristine upstream ZMK: the added code must then be inert. With quick tap
 * enabled only the end-of-case invariants apply (nothing stuck, no errors). */
static uint32_t fuzz_state;
static uint32_t fuzz_next(uint32_t bound) {
    fuzz_state = fuzz_state * 1664525u + 1013904223u;
    return (fuzz_state >> 8) % bound;
}
static void fuzz(void) {
    const char *seed = getenv("HOLD_TAP_FUZZ_SEED");
    const char *quick = getenv("HOLD_TAP_FUZZ_QUICK");
    fuzz_state = seed ? (uint32_t)strtoul(seed, NULL, 10) : 1u;
    if (quick == NULL || strcmp(quick, "0") == 0) {
        mt_config.quick_tap_ms = -1;
        lt_quick_config.quick_tap_ms = -1;
    }
    static const int steps[] = {1, 5, 20, 40, 60, 90, 120, 150, 199, 200, 201, 260};
    int64_t at = 1000;
    for (int i = 0; i < 60; i++) {
        at += steps[fuzz_next(ARRAY_SIZE(steps))];
        if (at < now) at = now; /* Replaying captured events sleeps 10 ms each. */
        enum position position = (enum position)fuzz_next(POSITION_COUNT);
        position_at(position, !physical_held[position], at);
    }
    for (int position = 0; position < POSITION_COUNT; position++) {
        if (physical_held[position]) {
            at = MAX(at + 30, now);
            position_at((enum position)position, false, at);
        }
    }
    advance_to(MAX(at, now) + 1000);
    if (getenv("HOLD_TAP_FUZZ_PRINT") != NULL) {
        for (size_t i = 0; i < observed_count; i++) {
            printf("%s%c@%" PRId64 " ", code_name(observed[i].kind, observed[i].code),
                   observed[i].pressed ? '+' : '-', observed[i].delivered_at);
        }
        putchar('\n');
    }
}

struct test_case { const char *name; void (*run)(void); };
#define TEST(name) {#name, name}
static const struct test_case cases[] = {
    /* Ordinary resolution: upstream behaviour with the shipped configuration. */
    TEST(ordinary_tap), TEST(isolated_hold), TEST(mt_chord_is_hold_preferred),
    TEST(first_release_199), TEST(first_release_200), TEST(first_release_201),
    TEST(delayed_short_press), TEST(delayed_long_press),
    TEST(mt_then_lt_overlap), TEST(lt_then_mt_inner_tap),
    TEST(stock_lt_tap_no_quick), TEST(stock_lt_exact_timer),
    TEST(modifier_keycode_capture_replay), TEST(timer_cancel_queued),
    /* Tap, release, press again and hold: the tap key stays down. */
    TEST(repeat_long_hold_release_stops),
    TEST(gap_199), TEST(gap_200), TEST(gap_201), TEST(gap_zero), TEST(fast_repeated_taps),
    TEST(long_repeat_does_not_rearm), TEST(boundary_tap_does_not_arm),
    TEST(intervening_key), TEST(intervening_modifier),
    TEST(chord_then_repress_not_quick), TEST(hold_then_repress_not_quick),
    TEST(late_hold_release_not_quick),
    TEST(different_mt_not_quick), TEST(interrupted_tap_key), TEST(interrupted_tap_modifier),
    TEST(interrupted_repeat_does_not_rearm), TEST(lt_quick_repeat),
    TEST(other_mt_hold_release_keeps_delete_repeat), TEST(other_mt_hold_release_keeps_bspc_repeat),
    TEST(other_mt_chord_release_keeps_delete_repeat), TEST(other_mt_chord_release_keeps_bspc_repeat),
    TEST(lt_hold_then_mt_tap_repeat),
    TEST(delayed_release_quick), TEST(delayed_release_expired),
    TEST(buffered_mt_repeat_199), TEST(buffered_mt_expired_201),
    TEST(normal_key_held), TEST(other_key_during_repeat),
};
/* Not in --list: driven by scripts/test-hold-tap.sh with a seed. */
static const struct test_case fuzz_case = TEST(fuzz);

static void check_finished(void) {
    /* Every case must release every input and leave no delayed/stuck output. */
    size_t event_count_before_drain = observed_count;
    advance_to(now + 5000);
    CHECK_EQ(observed_count, event_count_before_drain);
    CHECK_EQ(log_errors, 0);
    CHECK(position_listener_calls > 0);
    size_t delivered_keycodes = 0;
    for (size_t i = 0; i < observed_count; i++) {
        if (observed[i].kind == 'K') delivered_keycodes++;
    }
    CHECK(keycode_listener_calls >= delivered_keycodes);
    CHECK(undecided_hold_tap == NULL);
    for (size_t i = 0; i < ARRAY_SIZE(keys_held); i++) CHECK(!keys_held[i]);
    for (size_t i = 0; i < ARRAY_SIZE(layers_held); i++) CHECK(!layers_held[i]);
    for (size_t i = 0; i < POSITION_COUNT; i++) {
        CHECK(!physical_held[i]);
        CHECK(!keymap_held[i]);
    }
    for (size_t i = 0; i < ARRAY_SIZE(active_hold_taps); i++) {
        CHECK_EQ(active_hold_taps[i].position, ZMK_BHV_HOLD_TAP_POSITION_NOT_USED);
        CHECK(!active_hold_taps[i].work.pending);
        CHECK(!active_hold_taps[i].work.queued);
        CHECK(!active_hold_taps[i].work.running);
    }
    for (size_t i = 0; i < ARRAY_SIZE(captured_events); i++) CHECK_EQ(captured_events[i].tag, ET_NONE);
}
int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--list") == 0) {
        for (size_t i = 0; i < ARRAY_SIZE(cases); i++) puts(cases[i].name);
        return EXIT_SUCCESS;
    }
    if (argc != 2) {
        fprintf(stderr, "usage: %s --list | CASE_NAME\n", argv[0]);
        return EXIT_FAILURE;
    }
    test_name = argv[1];
    for (size_t i = 0; i <= ARRAY_SIZE(cases); i++) {
        const struct test_case *test = i < ARRAY_SIZE(cases) ? &cases[i] : &fuzz_case;
        if (strcmp(test_name, test->name) != 0) continue;
        CHECK_EQ(behavior_hold_tap_init(&mt_device), 0);
        CHECK_EQ(behavior_hold_tap_init(&lt_device), 0);
        CHECK_EQ(scheduled_count, ARRAY_SIZE(active_hold_taps));
        test->run();
        check_finished();
        if (test != &fuzz_case) printf("PASS %s\n", test_name);
        return EXIT_SUCCESS;
    }
    fprintf(stderr, "unknown test: %s\n", test_name);
    return EXIT_FAILURE;
}

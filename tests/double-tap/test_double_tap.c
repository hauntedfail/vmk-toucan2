/*
 * Host tests for the two-finger double-tap input processor.
 *
 * The trackpad reports a two-finger tap as a press and a release of BTN_1
 * (the right mouse button). On a macOS endpoint the processor holds a tap
 * back for a short window: a second tap within it becomes "smart zoom", a
 * lone tap becomes the right click it always was, slightly later.
 *
 * The real src/input_processor_double_tap.c is compiled into this file.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <string.h>

#include "../../src/input_processor_double_tap.c"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* ---- mocked platform ---------------------------------------------------- */

struct invocation {
    const char *behavior;
    bool pressed;
    uint32_t position;
    int64_t timestamp;
};

static struct invocation invocations[16];
static int invocation_count;
static int invoke_result;
static bool mac_mode;
static int64_t now_ms;
static struct k_work_delayable *scheduled;

int zmk_behavior_invoke_binding(const struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed) {
    if (invocation_count < (int)ARRAY_SIZE(invocations)) {
        invocations[invocation_count] = (struct invocation){.behavior = binding->behavior_dev,
                                                            .pressed = pressed,
                                                            .position = event.position,
                                                            .timestamp = event.timestamp};
    }
    invocation_count++;
    return invoke_result;
}

bool cg_toggle_is_enabled(void) { return mac_mode; }

int64_t k_uptime_get(void) { return now_ms; }

void k_work_init_delayable(struct k_work_delayable *work, void (*handler)(struct k_work *work)) {
    work->handler = handler;
    work->pending = false;
}

int k_work_reschedule(struct k_work_delayable *work, k_timeout_t delay) {
    work->pending = true;
    work->delay_ms = delay;
    scheduled = work;
    return 0;
}

int k_work_cancel_delayable(struct k_work_delayable *work) {
    work->pending = false;
    return 0;
}

/* ---- fixture ------------------------------------------------------------ */

static const struct zmk_behavior_binding bindings[] = {
    {.behavior_dev = "right_click"},
    {.behavior_dev = "smart_zoom"},
};

static struct ip_double_tap_config config;
static struct ip_double_tap_data data;
static struct device dev = {.config = &config, .data = &data};
static struct zmk_input_processor_state state = {.input_device_index = 2};

static void reset(bool only_in_mac_mode) {
    memset(invocations, 0, sizeof(invocations));
    memset(&data, 0, sizeof(data));
    invocation_count = 0;
    invoke_result = 0;
    mac_mode = true;
    now_ms = 1000;
    scheduled = NULL;
    config = (struct ip_double_tap_config){.index = 3,
                                           .code = INPUT_BTN_1,
                                           .window_ms = 250,
                                           .require_cg_swap = only_in_mac_mode,
                                           .bindings = bindings};
    CHECK(ip_double_tap_init(&dev) == 0);
}

static int send(uint16_t type, uint16_t code, int32_t value) {
    struct input_event event = {.sync = 1, .type = (uint8_t)type, .code = code, .value = value};
    return ip_double_tap_driver_api.handle_event(&dev, &event, 0, 0, &state);
}

/* One two-finger tap: press and release back to back. Both results. */
static void tap(int *press, int *release) {
    *press = send(INPUT_EV_KEY, INPUT_BTN_1, 1);
    *release = send(INPUT_EV_KEY, INPUT_BTN_1, 0);
}

static bool timer_pending(void) { return scheduled != NULL && scheduled->pending; }

static void fire_timer(void) {
    if (timer_pending()) {
        scheduled->pending = false;
        scheduled->handler(&scheduled->work);
    }
}

/* Invocations `first` and `first + 1` are one tap of `behavior`. */
static void check_tap(int first, const char *behavior) {
    CHECK(strcmp(invocations[first].behavior, behavior) == 0);
    CHECK(invocations[first].pressed);
    CHECK(strcmp(invocations[first + 1].behavior, behavior) == 0);
    CHECK(!invocations[first + 1].pressed);
    CHECK(invocations[first].position == invocations[first + 1].position);
    CHECK(invocations[first].position == ZMK_VIRTUAL_KEY_POSITION_BEHAVIOR_INPUT_PROCESSOR(2, 3));
}

/* ---- cases -------------------------------------------------------------- */

static void test_single_tap_is_a_delayed_right_click(void) {
    int press, release;

    reset(true);
    tap(&press, &release);
    CHECK(press == ZMK_INPUT_PROC_STOP && release == ZMK_INPUT_PROC_STOP);
    CHECK(invocation_count == 0);
    CHECK(timer_pending());
    CHECK(scheduled->delay_ms == 250);

    now_ms += 250;
    fire_timer();
    CHECK(invocation_count == 2);
    check_tap(0, "right_click");
    CHECK(invocations[0].timestamp == 1250);
    CHECK(!timer_pending());

    /* The timer firing again by mistake does nothing. */
    scheduled->handler(&scheduled->work);
    CHECK(invocation_count == 2);
}

static void test_double_tap_is_smart_zoom(void) {
    int press, release;

    reset(true);
    tap(&press, &release);
    now_ms += 120;
    tap(&press, &release);
    CHECK(press == ZMK_INPUT_PROC_STOP && release == ZMK_INPUT_PROC_STOP);
    CHECK(invocation_count == 2);
    check_tap(0, "smart_zoom");
    CHECK(!timer_pending());

    /* No right click follows. */
    fire_timer();
    CHECK(invocation_count == 2);
}

static void test_third_tap_starts_over(void) {
    int press, release;

    reset(true);
    tap(&press, &release);
    tap(&press, &release);
    tap(&press, &release);
    CHECK(invocation_count == 2);
    CHECK(timer_pending());
    fire_timer();
    CHECK(invocation_count == 4);
    check_tap(0, "smart_zoom");
    check_tap(2, "right_click");
}

static void test_two_slow_taps_are_two_right_clicks(void) {
    int press, release;

    reset(true);
    tap(&press, &release);
    now_ms += 250;
    fire_timer();
    now_ms += 50;
    tap(&press, &release);
    now_ms += 250;
    fire_timer();
    CHECK(invocation_count == 4);
    check_tap(0, "right_click");
    check_tap(2, "right_click");
}

static void test_other_events_pass(void) {
    reset(true);
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_0, 1) == ZMK_INPUT_PROC_CONTINUE);
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_0, 0) == ZMK_INPUT_PROC_CONTINUE);
    CHECK(send(INPUT_EV_REL, INPUT_BTN_1, 5) == ZMK_INPUT_PROC_CONTINUE);
    CHECK(invocation_count == 0);
    CHECK(!timer_pending());
}

static void test_release_without_swallowed_press_passes(void) {
    reset(true);
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 0) == ZMK_INPUT_PROC_CONTINUE);
    CHECK(invocation_count == 0);
}

/* On a Windows endpoint there is no smart zoom: the tap is an ordinary right
 * click with no delay, handled by the input listener as before. */
static void test_other_os_is_untouched(void) {
    int press, release;

    reset(true);
    mac_mode = false;
    tap(&press, &release);
    CHECK(press == ZMK_INPUT_PROC_CONTINUE && release == ZMK_INPUT_PROC_CONTINUE);
    tap(&press, &release);
    CHECK(press == ZMK_INPUT_PROC_CONTINUE && release == ZMK_INPUT_PROC_CONTINUE);
    CHECK(invocation_count == 0);
    CHECK(!timer_pending());
}

/* The endpoint changes between press and release, or while a tap is held
 * back: nothing is lost and no button stays down. */
static void test_mode_change_in_the_middle(void) {
    int press, release;

    reset(true);
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 1) == ZMK_INPUT_PROC_STOP);
    mac_mode = false;
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 0) == ZMK_INPUT_PROC_STOP);
    /* The held-back tap still becomes its right click. */
    fire_timer();
    CHECK(invocation_count == 2);
    check_tap(0, "right_click");

    /* A press let through is followed by a release let through. */
    reset(true);
    mac_mode = false;
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 1) == ZMK_INPUT_PROC_CONTINUE);
    mac_mode = true;
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 0) == ZMK_INPUT_PROC_CONTINUE);
    tap(&press, &release);
    CHECK(press == ZMK_INPUT_PROC_STOP && release == ZMK_INPUT_PROC_STOP);
}

/* A swallowed press whose release never reaches this processor (the release
 * went through another processor chain, for example while a layer with its
 * own trackpad processors was held). The next press that is passed through
 * must get its release passed through too, or the button would stay down. */
static void test_lost_release_does_not_eat_a_later_one(void) {
    reset(true);
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 1) == ZMK_INPUT_PROC_STOP);
    fire_timer(); /* the held-back tap became its right click */

    mac_mode = false;
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 1) == ZMK_INPUT_PROC_CONTINUE);
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 0) == ZMK_INPUT_PROC_CONTINUE);
}

static void test_always_on_without_the_swap_requirement(void) {
    int press, release;

    reset(false);
    mac_mode = false;
    tap(&press, &release);
    tap(&press, &release);
    CHECK(press == ZMK_INPUT_PROC_STOP);
    CHECK(invocation_count == 2);
    check_tap(0, "smart_zoom");
}

static void test_behavior_error_is_reported(void) {
    int press, release;

    reset(true);
    tap(&press, &release);
    invoke_result = -ENOMEM;
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 1) == -ENOMEM);
    /* The state is clean afterwards: the next tap is a first tap again. */
    invoke_result = 0;
    CHECK(send(INPUT_EV_KEY, INPUT_BTN_1, 0) == ZMK_INPUT_PROC_STOP);
    invocation_count = 0;
    tap(&press, &release);
    CHECK(timer_pending());
    CHECK(invocation_count == 0);
}

int main(void) {
    test_single_tap_is_a_delayed_right_click();
    test_double_tap_is_smart_zoom();
    test_third_tap_starts_over();
    test_two_slow_taps_are_two_right_clicks();
    test_other_events_pass();
    test_release_without_swallowed_press_passes();
    test_other_os_is_untouched();
    test_mode_change_in_the_middle();
    test_lost_release_does_not_eat_a_later_one();
    test_always_on_without_the_swap_requirement();
    test_behavior_error_is_reported();

    if (failures != 0) {
        fprintf(stderr, "%d double-tap check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: two-finger double-tap processor (real C, mocked platform)\n");
    return 0;
}

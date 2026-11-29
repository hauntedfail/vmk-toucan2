/* SPDX-License-Identifier: MIT */
/*
 * Host consumer test: verifies src/behavior_hold_tap_qmk.c consumes patched
 * mt_* and lt_* UF2 configuration options (tapping_term_ms, quick_tap_ms,
 * require_prior_idle_ms, flavor, retro_tap).
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../hold-tap/host_platform.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "../../src/behavior_hold_tap_qmk.c"
#pragma GCC diagnostic pop

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

const struct zmk_event_type host_position_event_type = {"position_state_changed"};
const struct zmk_event_type host_keycode_event_type = {"keycode_state_changed"};

static struct behavior_hold_tap_config mt_cfg = {
    .tapping_term_ms = 200,
    .quick_tap_ms = 200,
    .require_prior_idle_ms = -1,
    .flavor = FLAVOR_HOLD_PREFERRED,
    .hold_behavior_dev = "kp",
    .tap_behavior_dev = "kp",
    .vmk_uf2_slot = VMK_UF2_HT_SLOT_MT,
};
static struct behavior_hold_tap_config lt_cfg = {
    .tapping_term_ms = 200,
    .quick_tap_ms = -1,
    .require_prior_idle_ms = -1,
    .flavor = FLAVOR_TAP_PREFERRED,
    .hold_behavior_dev = "mo",
    .tap_behavior_dev = "kp",
    .vmk_uf2_slot = VMK_UF2_HT_SLOT_LT,
};
static const struct device mt_dev = {.config = &mt_cfg};
static const struct device lt_dev = {.config = &lt_cfg};

static int64_t host_now;
static int64_t last_sched_delay = -1;
static const char *last_invoked_dev;
static uint32_t last_invoked_param1;
static bool last_invoked_pressed;

void host_log(bool error, const char *fmt, ...) { (void)error; (void)fmt; }
int64_t k_uptime_get(void) { return host_now; }
void k_msleep(int32_t ms) { host_now += ms; }
void k_work_init_delayable(struct k_work_delayable *w, void (*h)(struct k_work *)) {
    w->work.handler = h;
    w->pending = false;
}
int k_work_schedule(struct k_work_delayable *w, k_timeout_t delay) {
    w->pending = true;
    w->due = host_now + delay;
    last_sched_delay = delay;
    return 0;
}
int k_work_cancel_delayable(struct k_work_delayable *w) {
    w->pending = false;
    return 0;
}
const struct device *zmk_behavior_get_binding(const char *name) {
    if (strcmp(name, "mt") == 0) return &mt_dev;
    if (strcmp(name, "lt") == 0) return &lt_dev;
    return NULL;
}
int zmk_behavior_invoke_binding(struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed) {
    (void)event;
    last_invoked_dev = binding->behavior_dev;
    last_invoked_param1 = binding->param1;
    last_invoked_pressed = pressed;
    return 0;
}
int zmk_event_manager_raise_at(zmk_event_t *eh, const struct zmk_listener *l) {
    (void)eh; (void)l;
    return 0;
}

static void apply_cfg(const struct vmk_uf2_config *c) {
    struct vmk_uf2_config tmp = *c;
    tmp.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    tmp.crc32 = vmk_uf2_config_crc32(&tmp);
    CHECK(vmk_uf2_config_reload_from(&tmp));
}

int main(void) {
    struct vmk_uf2_config cfg;
    CHECK(behavior_hold_tap_init(&mt_dev) == 0);

    /* Patch MT tapping_term_ms = 340, LT tapping_term_ms = 145, MT retro_tap = ON */
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.mt_tapping_term_ms = 340u;
    cfg.mt_quick_tap_ms = 120;
    cfg.mt_require_prior_idle_ms = 80;
    cfg.mt_flavor = VMK_UF2_HT_FLAVOR_TAP_PREFERRED;
    cfg.feature_flags |= VMK_UF2_FEAT_MT_RETRO_TAP;
    cfg.lt_tapping_term_ms = 145u;
    cfg.lt_flavor = VMK_UF2_HT_FLAVOR_HOLD_PREFERRED;
    apply_cfg(&cfg);

    /* 1. MT schedules patched 340 ms timer */
    host_now = 1000;
    struct zmk_behavior_binding mt_b = {.behavior_dev = "mt", .param1 = 0xe3, .param2 = 0x2a};
    struct zmk_behavior_binding_event ev = {.layer = 0, .position = 1, .timestamp = host_now};
    on_hold_tap_binding_pressed(&mt_b, ev);
    CHECK(last_sched_delay == 340);

    /* Timer expires at +340 -> STATUS_HOLD_TIMER, retro_tap suppresses immediate hold press,
     * then releasing emits tap key (0x2a)! */
    host_now = 1350;
    last_invoked_param1 = 0;
    ev.timestamp = host_now;
    on_hold_tap_binding_released(&mt_b, ev);
    CHECK(last_invoked_param1 == 0x2a);

    /* 2. LT schedules patched 145 ms timer */
    host_now = 2000;
    struct zmk_behavior_binding lt_b = {.behavior_dev = "lt", .param1 = 1, .param2 = 0x2c};
    ev = (struct zmk_behavior_binding_event){.layer = 0, .position = 2, .timestamp = host_now};
    on_hold_tap_binding_pressed(&lt_b, ev);
    CHECK(last_sched_delay == 145);
    host_now = 2050;
    ev.timestamp = host_now;
    on_hold_tap_binding_released(&lt_b, ev);
    CHECK(last_invoked_param1 == 0x2c);

    if (failures != 0) {
        fprintf(stderr, "%d hold-tap UF2 consumer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: behavior_hold_tap_qmk consumes UF2 config (mt/lt terms, flavor, retro_tap)\n");
    return 0;
}

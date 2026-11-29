/* SPDX-License-Identifier: MIT */
/*
 * Host consumer test: verifies src/cg_toggle.c, src/cg_zoom.c, src/cg_nav.c,
 * src/cg_swipe.c, and src/input_processor_double_tap.c consume their patched
 * UF2 configuration options at runtime.
 */

#include <stdio.h>
#include <string.h>

#include "../../src/cg_toggle.c"
#undef DT_DRV_COMPAT
#include "../../src/cg_zoom.c"
#undef DT_DRV_COMPAT
#include "../../src/cg_nav.c"
#undef DT_DRV_COMPAT
#include "../../src/cg_swipe.c"
#undef DT_DRV_COMPAT
#include "../../src/input_processor_double_tap.c"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static struct zmk_endpoint_instance host_ep = {.transport = ZMK_TRANSPORT_USB};
static int64_t host_now_ms = 1000;
static int64_t last_reschedule_ms = -1;

struct key_ev {
    uint32_t encoded;
    bool pressed;
};
static struct key_ev key_evs[16];
static int key_ev_count;

struct zmk_endpoint_instance zmk_endpoints_selected(void) { return host_ep; }
int zmk_endpoint_instance_to_index(struct zmk_endpoint_instance ep) {
    return ep.transport == ZMK_TRANSPORT_USB ? 0 : 1 + ep.ble.profile_index;
}
int zmk_endpoints_send_report(uint16_t usage_page) {
    (void)usage_page;
    return 0;
}
void k_work_init_delayable(struct k_work_delayable *work, void (*handler)(struct k_work *)) {
    work->handler = handler;
    work->pending = false;
}
int k_work_reschedule(struct k_work_delayable *work, k_timeout_t delay) {
    work->pending = true;
    work->delay_ms = delay;
    last_reschedule_ms = delay;
    return 0;
}
bool k_work_delayable_is_pending(const struct k_work_delayable *work) { return work->pending; }
int k_work_cancel_delayable(struct k_work_delayable *work) {
    work->pending = false;
    return 0;
}
int64_t k_uptime_get(void) { return host_now_ms; }
int settings_save_one(const char *name, const void *value, size_t len) {
    (void)name;
    (void)value;
    (void)len;
    return 0;
}
int settings_name_steq(const char *name, const char *key, const char **next) {
    size_t n = strlen(key);
    if (next != NULL) *next = NULL;
    if (strncmp(name, key, n) != 0) return 0;
    if (name[n] == '\0') return 1;
    if (name[n] == '/') {
        if (next != NULL) *next = name + n + 1;
        return 1;
    }
    return 0;
}
int raise_zmk_keycode_state_changed_from_encoded(uint32_t encoded, bool pressed, int64_t ts) {
    (void)ts;
    if (key_ev_count < 16) {
        key_evs[key_ev_count++] = (struct key_ev){.encoded = encoded, .pressed = pressed};
    }
    return 0;
}
int zmk_behavior_invoke_binding(const struct zmk_behavior_binding *binding,
                                struct zmk_behavior_binding_event event, bool pressed) {
    (void)binding;
    (void)event;
    (void)pressed;
    return 0;
}

static struct cg_zoom_config zoom_in_cfg = {.direction = CG_ZOOM_IN};
static struct cg_nav_config nav_back_cfg = {.direction = CG_NAV_BACK};
static struct cg_swipe_config swipe_up_cfg = {.direction = CG_SWIPE_UP};
static const struct device zoom_in_dev = {.config = &zoom_in_cfg};
static const struct device nav_back_dev = {.config = &nav_back_cfg};
static const struct device swipe_up_dev = {.config = &swipe_up_cfg};

const struct device *zmk_behavior_get_binding(const char *name) {
    if (strcmp(name, "zoom_in") == 0) return &zoom_in_dev;
    if (strcmp(name, "nav_back") == 0) return &nav_back_dev;
    if (strcmp(name, "swipe_up") == 0) return &swipe_up_dev;
    return NULL;
}

static void apply_cfg(const struct vmk_uf2_config *c) {
    struct vmk_uf2_config tmp = *c;
    tmp.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    tmp.crc32 = vmk_uf2_config_crc32(&tmp);
    CHECK(vmk_uf2_config_reload_from(&tmp));
}

int main(void) {
    struct vmk_uf2_config cfg;
    (void)host_settings_set;
    (void)host_listener;
    host_sys_init();

    /* 1. Default endpoint bitmask + save delay from UF2 config */
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.cg_default_endpoints = 0x05u; /* USB (bit 0) + BLE 1 (bit 2) */
    cfg.cg_save_delay_ms = 2345u;
    apply_cfg(&cfg);

    host_ep = (struct zmk_endpoint_instance){.transport = ZMK_TRANSPORT_USB};
    CHECK(cg_toggle_is_enabled() == true);
    host_ep = (struct zmk_endpoint_instance){.transport = ZMK_TRANSPORT_BLE, .ble = {.profile_index = 0}};
    CHECK(cg_toggle_is_enabled() == false);
    host_ep = (struct zmk_endpoint_instance){.transport = ZMK_TRANSPORT_BLE, .ble = {.profile_index = 1}};
    CHECK(cg_toggle_is_enabled() == true);

    cg_toggle_set_enabled(false);
    CHECK(last_reschedule_ms == 2345);

    /* 2. Disabling CG toggle feature forces cg_toggle_is_enabled() == false */
    cfg.feature_flags &= ~VMK_UF2_FEAT_CG_TOGGLE_ENABLED;
    apply_cfg(&cfg);
    host_ep = (struct zmk_endpoint_instance){.transport = ZMK_TRANSPORT_USB};
    CHECK(cg_toggle_is_enabled() == false);

    /* 3. Zoom marker toggle: disabled -> only 2 key events (no F20 marker) */
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.feature_flags &= ~VMK_UF2_FEAT_ZOOM_MARKER_ENABLED;
    apply_cfg(&cfg);
    key_ev_count = 0;
    struct zmk_behavior_binding zb = {.behavior_dev = "zoom_in"};
    struct zmk_behavior_binding_event zev = {.position = 1, .timestamp = 10};
    CHECK(cg_zoom_driver_api.binding_pressed(&zb, zev) == 0);
    CHECK(key_ev_count == 2);
    CHECK(key_evs[0].encoded == LC(EQUAL));

    /* 4. Gesture OS mode overrides for cg_nav and cg_swipe */
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.cg_default_endpoints = 0u;
    cfg.gesture_os_mode = VMK_UF2_GESTURE_OS_FORCE_MAC;
    apply_cfg(&cfg);
    cg_toggle_endpoint_states_known = false;
    cg_toggle_state = false;

    key_ev_count = 0;
    struct zmk_behavior_binding nb = {.behavior_dev = "nav_back"};
    CHECK(cg_nav_driver_api.binding_pressed(&nb, zev) == 0);
    CHECK(key_ev_count == 2 && key_evs[0].encoded == LC(LEFT_BRACKET));

    key_ev_count = 0;
    struct zmk_behavior_binding sb = {.behavior_dev = "swipe_up"};
    CHECK(cg_swipe_driver_api.binding_pressed(&sb, zev) == 0);
    CHECK(key_ev_count == 2 && key_evs[0].encoded == LC(LG(UP)));

    cfg.gesture_os_mode = VMK_UF2_GESTURE_OS_FORCE_WIN;
    cfg.cg_default_endpoints = 0x3Fu;
    apply_cfg(&cfg);
    key_ev_count = 0;
    CHECK(cg_nav_driver_api.binding_pressed(&nb, zev) == 0);
    CHECK(key_ev_count == 2 && key_evs[0].encoded == LA(LEFT));

    key_ev_count = 0;
    CHECK(cg_swipe_driver_api.binding_pressed(&sb, zev) == 0);
    CHECK(key_ev_count == 2 && key_evs[0].encoded == LG(TAB));

    /* 5. Double-tap input processor: enabled, require_cg_swap, and window_ms */
    static const struct zmk_behavior_binding dt_bindings[] = {
        {.behavior_dev = "right_click"},
        {.behavior_dev = "smart_zoom"},
    };
    struct ip_double_tap_config dt_cfg = {
        .index = 0,
        .code = INPUT_BTN_1,
        .window_ms = 250,
        .require_cg_swap = true,
        .bindings = dt_bindings,
    };
    struct ip_double_tap_data dt_data = {0};
    struct device dt_dev = {.config = &dt_cfg, .data = &dt_data};
    struct zmk_input_processor_state dt_st = {.input_device_index = 0};
    CHECK(ip_double_tap_init(&dt_dev) == 0);

    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.feature_flags &= ~VMK_UF2_FEAT_DOUBLE_TAP_ENABLED;
    apply_cfg(&cfg);
    struct input_event ev_down = {.type = INPUT_EV_KEY, .code = INPUT_BTN_1, .value = 1};
    CHECK(ip_double_tap_handle_event(&dt_dev, &ev_down, 0, 0, &dt_st) == ZMK_INPUT_PROC_CONTINUE);

    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.cg_default_endpoints = 0u;
    cfg.feature_flags |= VMK_UF2_FEAT_DOUBLE_TAP_ENABLED;
    cfg.feature_flags &= ~VMK_UF2_FEAT_DOUBLE_TAP_REQUIRE_CG;
    cfg.double_tap_window_ms = 410u;
    apply_cfg(&cfg);
    CHECK(ip_double_tap_handle_event(&dt_dev, &ev_down, 0, 0, &dt_st) == ZMK_INPUT_PROC_STOP);
    CHECK(last_reschedule_ms == 410);

    if (failures != 0) {
        fprintf(stderr, "%d CG/gesture/double-tap UF2 consumer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: cg_toggle, cg_zoom, cg_nav, cg_swipe, double_tap consume UF2 config\n");
    return 0;
}

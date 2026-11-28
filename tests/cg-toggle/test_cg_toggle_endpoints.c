/*
 * Host tests for the per-endpoint Ctrl/GUI swap state.
 *
 * The real src/cg_toggle.c is compiled into this file on the mocked platform
 * of host_platform.h. The swap state belongs to the endpoint the keyboard is
 * sending to (USB, or one of the BLE profiles), so selecting another profile
 * brings that host's own state with it.
 *
 * Every case runs in a fresh process (see scripts/test-cg-toggle.sh), which
 * resets all production statics without test-only hooks in the source.
 *
 * SPDX-License-Identifier: MIT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/cg_toggle.c"
#include "../../src/cg_toggle_report.c"

#define CENTRAL (!CONFIG_ZMK_SPLIT || CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* ---- mocked platform ---------------------------------------------------- */

#define NO_INDEX_OVERRIDE (-1000)

/* ZMK's own report: the logical state, which the swap must never modify. */
static struct zmk_hid_keyboard_report host_real_report;

struct zmk_hid_keyboard_report *__real_zmk_hid_get_keyboard_report(void) {
    return &host_real_report;
}

static struct zmk_endpoint_instance host_endpoint = {.transport = ZMK_TRANSPORT_USB};
static int host_index_override = NO_INDEX_OVERRIDE;
static int host_reports;
static bool host_last_report_enabled;

static struct k_work_delayable *host_work;

static int host_saves;
static int host_save_rc;
static char host_saved_name[64];
static uint8_t host_saved_value[8];
static size_t host_saved_len;
#if CENTRAL
static int host_change_callbacks;

static void host_change_cb(void) { host_change_callbacks++; }
#endif

struct zmk_endpoint_instance zmk_endpoints_selected(void) {
    if (!CENTRAL) {
        fprintf(stderr, "FAIL: the peripheral build asked for the selected endpoint\n");
        exit(1);
    }
    return host_endpoint;
}

int zmk_endpoint_instance_to_index(struct zmk_endpoint_instance endpoint) {
    if (host_index_override != NO_INDEX_OVERRIDE) {
        return host_index_override;
    }
    return endpoint.transport == ZMK_TRANSPORT_USB ? 0 : 1 + endpoint.ble.profile_index;
}

int zmk_endpoints_send_report(uint16_t usage_page) {
    CHECK(usage_page == HID_USAGE_KEY);
    host_reports++;
    host_last_report_enabled = cg_toggle_is_enabled();
    return 0;
}

void k_work_init_delayable(struct k_work_delayable *work, void (*handler)(struct k_work *work)) {
    work->handler = handler;
    work->pending = false;
}

int k_work_reschedule(struct k_work_delayable *work, k_timeout_t delay) {
    work->pending = true;
    work->delay_ms = delay;
    host_work = work;
    return 0;
}

bool k_work_delayable_is_pending(const struct k_work_delayable *work) { return work->pending; }

int k_work_cancel_delayable(struct k_work_delayable *work) {
    work->pending = false;
    return 0;
}

int settings_save_one(const char *name, const void *value, size_t len) {
    host_saves++;
    snprintf(host_saved_name, sizeof(host_saved_name), "%s", name);
    host_saved_len = len;
    memset(host_saved_value, 0, sizeof(host_saved_value));
    memcpy(host_saved_value, value, len < sizeof(host_saved_value) ? len : sizeof(host_saved_value));
    return host_save_rc;
}

/* Same contract as Zephyr: match one path element, report what follows it. */
int settings_name_steq(const char *name, const char *key, const char **next) {
    size_t key_len = strlen(key);

    if (next != NULL) {
        *next = NULL;
    }
    if (strncmp(name, key, key_len) != 0) {
        return 0;
    }
    if (name[key_len] == '\0') {
        return 1;
    }
    if (name[key_len] == '/') {
        if (next != NULL) {
            *next = name + key_len + 1;
        }
        return 1;
    }
    return 0;
}

static struct cg_toggle_config host_flip_config = {.mode = CG_TOGGLE_MODE_FLIP};
static struct cg_toggle_config host_on_config = {.mode = CG_TOGGLE_MODE_ON};
static struct cg_toggle_config host_off_config = {.mode = CG_TOGGLE_MODE_OFF};
static const struct device host_flip_device = {.config = &host_flip_config};
static const struct device host_on_device = {.config = &host_on_config};
static const struct device host_off_device = {.config = &host_off_config};

const struct device *zmk_behavior_get_binding(const char *name) {
    if (strcmp(name, "flip") == 0) {
        return &host_flip_device;
    }
    if (strcmp(name, "on") == 0) {
        return &host_on_device;
    }
    if (strcmp(name, "off") == 0) {
        return &host_off_device;
    }
    return NULL;
}

/* ---- helpers ------------------------------------------------------------ */

/* Used by the central cases only; the peripheral build has no endpoints. */
#define CENTRAL_ONLY __attribute__((unused))

CENTRAL_ONLY static void select_usb(void) {
    host_endpoint = (struct zmk_endpoint_instance){.transport = ZMK_TRANSPORT_USB};
}

CENTRAL_ONLY static void select_ble(int profile) {
    host_endpoint = (struct zmk_endpoint_instance){.transport = ZMK_TRANSPORT_BLE,
                                                   .ble = {.profile_index = profile}};
}

/* Endpoint index 0 is USB, 1..5 are BLE profiles 0..4. */
CENTRAL_ONLY static void select_index(int index) {
    if (index == 0) {
        select_usb();
    } else {
        select_ble(index - 1);
    }
}

CENTRAL_ONLY static bool enabled_on(int index) {
    struct zmk_endpoint_instance before = host_endpoint;
    select_index(index);
    bool enabled = cg_toggle_is_enabled();
    host_endpoint = before;
    return enabled;
}

/* The six endpoint states as a bit field, bit n = endpoint index n. */
CENTRAL_ONLY static unsigned all_states(void) {
    unsigned states = 0;
    for (int index = 0; index < ZMK_ENDPOINT_COUNT; index++) {
        if (enabled_on(index)) {
            states |= 1u << index;
        }
    }
    return states;
}

struct host_setting {
    const void *data;
    size_t len;
};

static ssize_t host_read(void *cb_arg, void *data, size_t len) {
    const struct host_setting *setting = cb_arg;
    size_t count = len < setting->len ? len : setting->len;
    memcpy(data, setting->data, count);
    return (ssize_t)count;
}

static int load(const char *key, const void *value, size_t len) {
    struct host_setting setting = {.data = value, .len = len};
    return host_settings_set(key, len, host_read, &setting);
}

static int load_legacy(bool enabled) { return load("enabled", &enabled, sizeof(enabled)); }

CENTRAL_ONLY static int load_states(uint32_t states) { return load("endpoints", &states, sizeof(states)); }

static bool save_pending(void) { return host_work != NULL && host_work->pending; }

static void run_pending_save(void) {
    if (save_pending()) {
        host_work->pending = false;
        host_work->handler(&host_work->work);
    }
}

CENTRAL_ONLY static uint32_t saved_states(void) {
    uint32_t states = 0;
    memcpy(&states, host_saved_value, sizeof(states));
    return states;
}

static int press(const char *behavior) {
    struct zmk_behavior_binding binding = {.behavior_dev = behavior};
    struct zmk_behavior_binding_event event = {.position = 0};
    int rc = cg_toggle_driver_api.binding_pressed(&binding, event);
    CHECK(cg_toggle_driver_api.binding_released(&binding, event) == ZMK_BEHAVIOR_OPAQUE);
    return rc;
}

/* ---- cases shared by both halves ---------------------------------------- */

static void parse_mode(void) {
    CHECK(cg_toggle_parse_mode("flip") == CG_TOGGLE_MODE_FLIP);
    CHECK(cg_toggle_parse_mode("on") == CG_TOGGLE_MODE_ON);
    CHECK(cg_toggle_parse_mode("off") == CG_TOGGLE_MODE_OFF);
    CHECK(cg_toggle_parse_mode("anything else") == CG_TOGGLE_MODE_FLIP);
    CHECK(cg_toggle_driver_api.locality == BEHAVIOR_LOCALITY_CENTRAL);
}

static void unknown_behavior_device(void) {
    CHECK(press("missing") == -ENODEV);
    CHECK(!cg_toggle_is_enabled());
    CHECK(!save_pending());
}

#if CENTRAL

/* ---- central: one state per endpoint ------------------------------------ */

static void default_off_everywhere(void) {
    CHECK(all_states() == 0);
    CHECK(host_reports == 0);
    CHECK(!save_pending());
}

/* The owner's case: profile 0 is the Mac (swap on), profile 1 is Windows. */
static void switching_profile_brings_its_state(void) {
    select_ble(0);
    cg_toggle_set_enabled(true);
    CHECK(cg_toggle_is_enabled());

    select_ble(1);
    CHECK(!cg_toggle_is_enabled());

    select_ble(0);
    CHECK(cg_toggle_is_enabled());

    select_ble(1);
    CHECK(!cg_toggle_is_enabled());
    CHECK(all_states() == 0x02);
}

static void usb_has_its_own_state(void) {
    select_usb();
    cg_toggle_set_enabled(true);
    select_ble(0);
    CHECK(!cg_toggle_is_enabled());
    select_usb();
    CHECK(cg_toggle_is_enabled());
    CHECK(all_states() == 0x01);
}

static void every_endpoint_is_independent(void) {
    for (int index = 0; index < ZMK_ENDPOINT_COUNT; index += 2) {
        select_index(index);
        cg_toggle_set_enabled(true);
    }
    CHECK(all_states() == 0x15);

    for (int index = 0; index < ZMK_ENDPOINT_COUNT; index++) {
        select_index(index);
        cg_toggle_set_enabled(!cg_toggle_is_enabled());
    }
    CHECK(all_states() == 0x2A);
}

static void toggle_key_changes_current_endpoint_only(void) {
    select_ble(0);
    CHECK(press("flip") == ZMK_BEHAVIOR_OPAQUE);
    CHECK(all_states() == 0x02);

    select_ble(1);
    CHECK(press("flip") == ZMK_BEHAVIOR_OPAQUE);
    CHECK(all_states() == 0x06);
    CHECK(press("flip") == ZMK_BEHAVIOR_OPAQUE);
    CHECK(all_states() == 0x02);
}

static void on_and_off_keys_change_current_endpoint_only(void) {
    select_ble(2);
    press("on");
    press("on");
    CHECK(all_states() == 0x08);

    select_ble(3);
    press("off");
    CHECK(all_states() == 0x08);

    select_ble(2);
    press("off");
    CHECK(all_states() == 0);
}

static void report_resent_when_state_changes(void) {
    select_ble(0);
    cg_toggle_set_enabled(true);
    CHECK(host_reports == 1);
    /* The report is built after the change, with the new mapping. */
    CHECK(host_last_report_enabled);

    cg_toggle_set_enabled(true);
    CHECK(host_reports == 1);

    cg_toggle_set_enabled(false);
    CHECK(host_reports == 2);
    CHECK(!host_last_report_enabled);
}

/* What each host receives: the report is built for the selected endpoint. */
static void report_uses_mapping_of_selected_endpoint(void) {
    select_ble(0);
    cg_toggle_set_enabled(true);
    host_real_report.body.modifiers = CG_MOD_LCTL | CG_MOD_LSFT;

    select_ble(0);
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == (CG_MOD_LGUI | CG_MOD_LSFT));

    select_ble(1);
    CHECK(__wrap_zmk_hid_get_keyboard_report() == &host_real_report);
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == (CG_MOD_LCTL | CG_MOD_LSFT));

    select_usb();
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == (CG_MOD_LCTL | CG_MOD_LSFT));

    select_ble(0);
    CHECK(__wrap_zmk_hid_get_keyboard_report()->body.modifiers == (CG_MOD_LGUI | CG_MOD_LSFT));
    CHECK(host_real_report.body.modifiers == (CG_MOD_LCTL | CG_MOD_LSFT));
}

static void no_change_no_report_no_save(void) {
    select_ble(1);
    cg_toggle_set_enabled(false);
    CHECK(host_reports == 0);
    CHECK(!save_pending());
    CHECK(host_saves == 0);
}

static void save_writes_all_endpoint_states(void) {
    select_ble(0);
    cg_toggle_set_enabled(true);
    CHECK(save_pending());
    CHECK(host_work->delay_ms == CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS);
    CHECK(host_saves == 0);

    run_pending_save();
    CHECK(host_saves == 1);
    CHECK(strcmp(host_saved_name, "cg_toggle/endpoints") == 0);
    CHECK(host_saved_len == sizeof(uint32_t));
    CHECK(saved_states() == 0x02);

    select_usb();
    cg_toggle_set_enabled(true);
    run_pending_save();
    CHECK(host_saves == 2);
    CHECK(saved_states() == 0x03);
}

static void rapid_toggles_are_one_write(void) {
    select_ble(0);
    press("flip");
    press("flip");
    press("flip");
    select_ble(1);
    press("flip");
    CHECK(host_saves == 0);
    run_pending_save();
    CHECK(host_saves == 1);
    CHECK(saved_states() == 0x06);
}

static void sleep_flushes_pending_save(void) {
    zmk_event_t idle = {.is_activity = true, .activity = {.state = ZMK_ACTIVITY_IDLE}};
    zmk_event_t sleep = {.is_activity = true, .activity = {.state = ZMK_ACTIVITY_SLEEP}};
    zmk_event_t other = {.is_activity = false};

    select_ble(1);
    cg_toggle_set_enabled(true);

    CHECK(host_listener(&other) == ZMK_EV_EVENT_BUBBLE);
    CHECK(host_listener(&idle) == ZMK_EV_EVENT_BUBBLE);
    CHECK(host_saves == 0);
    CHECK(save_pending());

    CHECK(host_listener(&sleep) == ZMK_EV_EVENT_BUBBLE);
    CHECK(host_saves == 1);
    CHECK(saved_states() == 0x04);
    CHECK(!save_pending());

    /* Nothing pending: sleep must not write again. */
    CHECK(host_listener(&sleep) == ZMK_EV_EVENT_BUBBLE);
    CHECK(host_saves == 1);
}

/* Upgrade from the single global state: every endpoint starts from it. */
static void legacy_on_applies_to_every_endpoint(void) {
    CHECK(load_legacy(true) == 0);
    CHECK(all_states() == 0x3F);
    CHECK(host_reports == 0);
    CHECK(!save_pending());
}

static void legacy_off_applies_to_every_endpoint(void) {
    CHECK(load_legacy(false) == 0);
    CHECK(all_states() == 0);
}

/* The one manual step after the upgrade: turn the swap off on Windows. */
static void first_toggle_after_upgrade_keeps_the_others(void) {
    CHECK(load_legacy(true) == 0);

    select_ble(1);
    press("flip");
    CHECK(all_states() == 0x3B);

    run_pending_save();
    CHECK(strcmp(host_saved_name, "cg_toggle/endpoints") == 0);
    CHECK(saved_states() == 0x3B);

    select_ble(0);
    CHECK(cg_toggle_is_enabled());
    select_ble(1);
    CHECK(!cg_toggle_is_enabled());
}

static void restored_states_are_used(void) {
    CHECK(load_states(0x12) == 0);
    CHECK(all_states() == 0x12);
    CHECK(host_reports == 0);
    CHECK(!save_pending());
}

static void restored_states_win_over_legacy_loaded_first(void) {
    CHECK(load_legacy(true) == 0);
    CHECK(load_states(0x02) == 0);
    CHECK(all_states() == 0x02);
}

static void restored_states_win_over_legacy_loaded_last(void) {
    CHECK(load_states(0x02) == 0);
    CHECK(load_legacy(true) == 0);
    CHECK(all_states() == 0x02);
}

static void restored_all_off_wins_over_legacy_on(void) {
    CHECK(load_states(0) == 0);
    CHECK(load_legacy(true) == 0);
    CHECK(all_states() == 0);
}

static void toggle_keeps_restored_states_of_other_endpoints(void) {
    CHECK(load_states(0x21) == 0);
    select_ble(0);
    press("flip");
    CHECK(all_states() == 0x23);
    run_pending_save();
    CHECK(saved_states() == 0x23);
}

static void stored_bits_beyond_the_endpoints_are_dropped(void) {
    CHECK(load_states(0xFFFFFFC2u) == 0);
    CHECK(all_states() == 0x02);
    select_usb();
    press("flip");
    run_pending_save();
    CHECK(saved_states() == 0x03);
}

static void load_rejects_bad_input(void) {
    uint8_t one = 1;
    uint32_t four = 0x3F;

    CHECK(load_states(0x02) == 0);

    CHECK(load("endpoints", &one, sizeof(one)) == -EINVAL);
    CHECK(load("enabled", &four, sizeof(four)) == -EINVAL);
    CHECK(load("unknown", &one, sizeof(one)) == -ENOENT);
    CHECK(load("enabled/extra", &one, sizeof(one)) == -ENOENT);
    CHECK(load("endpoints/extra", &four, sizeof(four)) == -ENOENT);
    CHECK(load("endpointsx", &four, sizeof(four)) == -ENOENT);
    CHECK(all_states() == 0x02);
}

static void invalid_endpoint_index_is_off_and_ignored(void) {
    const int invalid[] = {-1, ZMK_ENDPOINT_COUNT, 32, 1000};

    CHECK(load_legacy(true) == 0);
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        host_index_override = invalid[i];
        CHECK(!cg_toggle_is_enabled());
        cg_toggle_set_enabled(true);
        press("flip");
        CHECK(!cg_toggle_is_enabled());
    }
    host_index_override = NO_INDEX_OVERRIDE;

    CHECK(host_reports == 0);
    CHECK(!save_pending());
    CHECK(all_states() == 0x3F);
}

static void change_callback_fires_on_toggle_and_load(void) {
    uint32_t stored = UINT32_C(1) << 2;

    cg_toggle_set_change_callback(host_change_cb);
    CHECK(host_change_callbacks == 0);

    CHECK(load("endpoints", &stored, sizeof(stored)) == 0);
    CHECK(host_change_callbacks == 1);

    select_ble(1);
    cg_toggle_set_enabled(true); /* no-op: already on */
    CHECK(host_change_callbacks == 1);

    cg_toggle_set_enabled(false);
    CHECK(host_change_callbacks == 2);
}

static void save_error_is_recorded_and_notifies_callback(void) {
    cg_toggle_set_change_callback(host_change_cb);
    CHECK(cg_toggle_last_save_error() == 0);

    select_ble(0);
    cg_toggle_set_enabled(true);
    CHECK(host_change_callbacks == 1);

    host_save_rc = -ENOSPC;
    run_pending_save();
    CHECK(cg_toggle_last_save_error() == -ENOSPC);
    CHECK(host_change_callbacks == 2);

    host_save_rc = 0;
    cg_toggle_set_enabled(false);
    run_pending_save();
    CHECK(cg_toggle_last_save_error() == 0);
    CHECK(host_change_callbacks == 4);
}

#else

/* ---- peripheral: unchanged single state, no endpoints ------------------- */

static void peripheral_keeps_single_state(void) {
    CHECK(!cg_toggle_is_enabled());
    cg_toggle_set_enabled(true);
    CHECK(cg_toggle_is_enabled());
    CHECK(host_reports == 0);

    run_pending_save();
    CHECK(host_saves == 1);
    CHECK(strcmp(host_saved_name, "cg_toggle/enabled") == 0);
    CHECK(host_saved_len == sizeof(bool));
    CHECK(host_saved_value[0] == 1);
}

static void peripheral_loads_single_state(void) {
    uint32_t states = 0x3F;

    CHECK(load_legacy(true) == 0);
    CHECK(cg_toggle_is_enabled());
    CHECK(load("endpoints", &states, sizeof(states)) == -ENOENT);
    CHECK(cg_toggle_is_enabled());
}

#endif /* CENTRAL */

/* ---- runner ------------------------------------------------------------- */

struct test_case {
    const char *name;
    void (*run)(void);
};

#define CASE(fn)                                                                                   \
    { #fn, fn }

static const struct test_case cases[] = {
    CASE(parse_mode),
    CASE(unknown_behavior_device),
#if CENTRAL
    CASE(default_off_everywhere),
    CASE(switching_profile_brings_its_state),
    CASE(usb_has_its_own_state),
    CASE(every_endpoint_is_independent),
    CASE(toggle_key_changes_current_endpoint_only),
    CASE(on_and_off_keys_change_current_endpoint_only),
    CASE(report_resent_when_state_changes),
    CASE(report_uses_mapping_of_selected_endpoint),
    CASE(no_change_no_report_no_save),
    CASE(save_writes_all_endpoint_states),
    CASE(rapid_toggles_are_one_write),
    CASE(sleep_flushes_pending_save),
    CASE(legacy_on_applies_to_every_endpoint),
    CASE(legacy_off_applies_to_every_endpoint),
    CASE(first_toggle_after_upgrade_keeps_the_others),
    CASE(restored_states_are_used),
    CASE(restored_states_win_over_legacy_loaded_first),
    CASE(restored_states_win_over_legacy_loaded_last),
    CASE(restored_all_off_wins_over_legacy_on),
    CASE(toggle_keeps_restored_states_of_other_endpoints),
    CASE(stored_bits_beyond_the_endpoints_are_dropped),
    CASE(load_rejects_bad_input),
    CASE(invalid_endpoint_index_is_off_and_ignored),
    CASE(change_callback_fires_on_toggle_and_load),
    CASE(save_error_is_recorded_and_notifies_callback),
#else
    CASE(peripheral_keeps_single_state),
    CASE(peripheral_loads_single_state),
#endif
};

int main(int argc, char **argv) {
    size_t count = sizeof(cases) / sizeof(cases[0]);

    if (argc != 2) {
        fprintf(stderr, "usage: %s --list | <case>\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--list") == 0) {
        for (size_t i = 0; i < count; i++) {
            printf("%s\n", cases[i].name);
        }
        return 0;
    }

    for (size_t i = 0; i < count; i++) {
        if (strcmp(argv[1], cases[i].name) != 0) {
            continue;
        }
        CHECK(host_sys_init() == 0);
        cases[i].run();
        printf("%s %s\n", failures == 0 ? "PASS" : "FAIL", cases[i].name);
        return failures == 0 ? 0 : 1;
    }

    fprintf(stderr, "unknown case: %s\n", argv[1]);
    return 2;
}

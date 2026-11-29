/* SPDX-License-Identifier: MIT */
/*
 * Host consumer test: verifies src/split_input_guard.c (central) and
 * src/split_input_relay.c (peripheral) consume their UF2 config flags.
 */

#include <stdio.h>
#include <string.h>

#ifdef TEST_PERIPHERAL
#include "../../src/split_input_relay.c"
#else
#include "../../src/split_input_guard.c"
#endif

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#ifdef TEST_PERIPHERAL
static int sent_count;
void host_log_warning(void) {}
k_spinlock_key_t k_spin_lock(struct k_spinlock *l) { l->held = 1; return 1; }
void k_spin_unlock(struct k_spinlock *l, k_spinlock_key_t k) { (void)k; l->held = 0; }
void k_work_queue_start(struct k_work_q *q, k_thread_stack_t *s, size_t sz, int p,
                        const struct k_work_queue_config *c) {
    (void)s; (void)sz; (void)p; (void)c; q->started = true;
}
int k_work_submit_to_queue(struct k_work_q *q, struct k_work *w) {
    (void)q; (void)w; return 1;
}
int __real_zmk_split_peripheral_report_event(const struct zmk_split_transport_peripheral_event *e) {
    (void)e; sent_count++; return 0;
}

int main(void) {
    struct vmk_uf2_config cfg;
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_RIGHT_PERIPHERAL);
    cfg.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    cfg.feature_flags &= ~VMK_UF2_FEAT_RELAY_DROP_ZERO_REL;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_reload_from(&cfg));

    CHECK(host_sys_init() == 0);
    CHECK(relay_queue.drop_zero_rel == false);

    cfg.feature_flags |= VMK_UF2_FEAT_RELAY_DROP_ZERO_REL;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_reload_from(&cfg));
    CHECK(host_sys_init() == 0);
    CHECK(relay_queue.drop_zero_rel == true);

    if (failures != 0) {
        fprintf(stderr, "%d peripheral UF2 consumer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split_input_relay consumes UF2 config (drop_zero_rel)\n");
    return 0;
}
#else
static int reported_count;
static int submit_count;
void host_guard_warning(void) {}
k_spinlock_key_t k_spin_lock(struct k_spinlock *l) { l->held = 1; return 1; }
void k_spin_unlock(struct k_spinlock *l, k_spinlock_key_t k) { (void)k; l->held = 0; }
int k_work_submit(struct k_work *w) { (void)w; submit_count++; return 1; }
int bt_conn_get_info(const struct bt_conn *c, struct bt_conn_info *info) {
    info->role = c->role; return 0;
}
int __real_zmk_input_split_report_peripheral_event(uint8_t reg, uint8_t type, uint16_t code,
                                                   int32_t value, bool sync) {
    (void)reg; (void)type; (void)code; (void)value; (void)sync;
    reported_count++;
    return 0;
}

int main(void) {
    struct vmk_uf2_config cfg;
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    cfg.feature_flags &= ~VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_reload_from(&cfg));

    split_input_guard_init(&guard_state);
    CHECK(__wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, 0x14a, 1, true) == 0);
    CHECK(reported_count == 1);
    CHECK(split_input_guard_held_count(&guard_state) == 0);

    struct bt_conn conn = {.role = BT_CONN_ROLE_CENTRAL};
    vmk_split_input_guard_cb.disconnected(&conn, 0x08);
    CHECK(submit_count == 0);

    cfg.feature_flags |= VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_reload_from(&cfg));
    CHECK(__wrap_zmk_input_split_report_peripheral_event(0, INPUT_EV_KEY, 0x14a, 1, true) == 0);
    CHECK(split_input_guard_held_count(&guard_state) == 1);
    vmk_split_input_guard_cb.disconnected(&conn, 0x08);
    CHECK(submit_count == 1);

    if (failures != 0) {
        fprintf(stderr, "%d central guard UF2 consumer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: split_input_guard consumes UF2 config (disconnect_guard_enabled)\n");
    return 0;
}
#endif

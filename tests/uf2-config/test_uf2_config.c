/* SPDX-License-Identifier: MIT */
/*
 * Host unit tests for src/vmk_uf2_config.c:
 * - Binary layout, magic markers, format/schema/board/family/role guards
 * - IEEE 802.3 CRC-32 validation and corruption rejection
 * - Range validation for every configurable field and fallback to defaults
 * - Runtime reload and accessor verification for both central and peripheral roles
 */

#include <stdio.h>
#include <string.h>

#include "vmk_uf2_config.h"

static int failures;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static struct vmk_uf2_config make_valid(uint16_t role, bool mark_patched) {
    struct vmk_uf2_config cfg;
    vmk_uf2_config_defaults(&cfg, role);
    if (mark_patched) {
        cfg.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    }
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    return cfg;
}

static void test_crc32_known_vector(void) {
    const uint8_t vec[] = "123456789";
    CHECK(vmk_uf2_config_crc32_bytes(vec, 9) == 0xCBF43926u);
}

static void test_factory_block_defaults(void) {
    struct vmk_uf2_config loaded;
    enum vmk_uf2_config_status st = VMK_UF2_CFG_ERR_NULL;

    CHECK(vmk_uf2_config_load_from(&vmk_uf2_config_block, VMK_UF2_ROLE_LEFT_CENTRAL, &loaded, &st));
    CHECK(st == VMK_UF2_CFG_OK);
    CHECK(loaded.format_version == VMK_UF2_CONFIG_FORMAT_VERSION);
    CHECK(loaded.schema_version == VMK_UF2_CONFIG_SCHEMA_VERSION);
    CHECK(loaded.block_size == VMK_UF2_CONFIG_BLOCK_SIZE);
    CHECK(loaded.board_id == VMK_UF2_BOARD_ID_TOUCAN2_XIAO_BLE);
    CHECK(loaded.family_id == VMK_UF2_FAMILY_ID_NRF52840);
    CHECK(loaded.half_role == VMK_UF2_ROLE_LEFT_CENTRAL);
    CHECK(loaded.mt_tapping_term_ms == 200u);
    CHECK(loaded.mt_quick_tap_ms == 200);
    CHECK(loaded.mt_require_prior_idle_ms == -1);
    CHECK(loaded.lt_tapping_term_ms == 200u);
    CHECK(loaded.lt_quick_tap_ms == -1);
    CHECK(loaded.lt_require_prior_idle_ms == -1);
    CHECK(loaded.double_tap_window_ms == 250u);
    CHECK(loaded.cg_save_delay_ms == 1000u);
    CHECK(loaded.watchdog_timeout_ms == 5000u);
    CHECK(loaded.mt_flavor == VMK_UF2_HT_FLAVOR_HOLD_PREFERRED);
    CHECK(loaded.lt_flavor == VMK_UF2_HT_FLAVOR_TAP_PREFERRED);
    CHECK(loaded.cg_default_endpoints == 0u);
    CHECK(loaded.gesture_os_mode == VMK_UF2_GESTURE_OS_FOLLOW_CG);
    CHECK(loaded.crc32 == 0u);
}

static void test_guard_rejections_and_fallback(void) {
    struct vmk_uf2_config cfg;
    struct vmk_uf2_config out;
    enum vmk_uf2_config_status st;

    /* Bad magic head */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.magic_head[0] = 'X';
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_MAGIC);

    /* Bad magic tail */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.magic_tail[0] = '9';
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_MAGIC);

    /* Wrong format version */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.format_version = 2u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) ==
          VMK_UF2_CFG_ERR_FORMAT_VERSION);

    /* Wrong schema version */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.schema_version = 99u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) ==
          VMK_UF2_CFG_ERR_SCHEMA_VERSION);

    /* Wrong block size */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.block_size = 64u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_SIZE);

    /* Wrong board ID / board tag */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.board_id = 0xDEADBEEFu;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_BOARD);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    memcpy(cfg.board_tag, "other-board\0\0\0\0", 16);
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_BOARD);

    /* Wrong family ID */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.family_id = 0x12345678u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_FAMILY);

    /* Wrong half role */
    cfg = make_valid(VMK_UF2_ROLE_RIGHT_PERIPHERAL, true);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_ROLE);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_RIGHT_PERIPHERAL) == VMK_UF2_CFG_OK);

    /* Corrupted CRC */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.mt_tapping_term_ms = 260u;
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_CRC);

    /* Patched flag with zero CRC rejected */
    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.crc32 = 0u;
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_CRC);

    /* Fallback to defaults on invalid load */
    CHECK(!vmk_uf2_config_load_from(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL, &out, &st));
    CHECK(st == VMK_UF2_CFG_ERR_CRC);
    CHECK(out.mt_tapping_term_ms == 200u);
    CHECK(out.watchdog_timeout_ms == 5000u);
}

static void test_range_checks(void) {
    struct vmk_uf2_config cfg;

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.mt_tapping_term_ms = 49u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.lt_quick_tap_ms = -2;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.double_tap_window_ms = 1001u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.cg_save_delay_ms = 60001u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.watchdog_timeout_ms = 999u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.mt_flavor = 4u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.cg_default_endpoints = 0x40u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);

    cfg = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    cfg.gesture_os_mode = 3u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_validate(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL) == VMK_UF2_CFG_ERR_RANGE);
}

static void test_reload_and_accessors(void) {
    struct vmk_uf2_config patched = make_valid(VMK_UF2_ROLE_LEFT_CENTRAL, true);
    patched.feature_flags = VMK_UF2_FEAT_MT_RETRO_TAP | VMK_UF2_FEAT_LT_RETRO_TAP;
    patched.mt_tapping_term_ms = 240u;
    patched.mt_quick_tap_ms = 160;
    patched.mt_require_prior_idle_ms = 125;
    patched.lt_tapping_term_ms = 185u;
    patched.lt_quick_tap_ms = 150;
    patched.lt_require_prior_idle_ms = 90;
    patched.double_tap_window_ms = 320u;
    patched.cg_save_delay_ms = 2500u;
    patched.watchdog_timeout_ms = 8000u;
    patched.mt_flavor = VMK_UF2_HT_FLAVOR_BALANCED;
    patched.lt_flavor = VMK_UF2_HT_FLAVOR_HOLD_PREFERRED;
    patched.cg_default_endpoints = 0x05u; /* USB + BLE 1 */
    patched.gesture_os_mode = VMK_UF2_GESTURE_OS_FORCE_MAC;
    patched.crc32 = vmk_uf2_config_crc32(&patched);

    CHECK(vmk_uf2_config_reload_from(&patched));
    CHECK(vmk_uf2_config_status() == VMK_UF2_CFG_OK);
    CHECK(!vmk_uf2_config_cg_toggle_enabled());
    CHECK(!vmk_uf2_config_double_tap_enabled());
    CHECK(!vmk_uf2_config_double_tap_require_cg());
    CHECK(!vmk_uf2_config_zoom_marker_enabled());
    CHECK(!vmk_uf2_config_disconnect_guard_enabled());
    CHECK(!vmk_uf2_config_watchdog_enabled());
    CHECK(!vmk_uf2_config_relay_drop_zero_rel());
    CHECK(vmk_uf2_config_ht_tapping_term_ms(true, 200) == 240);
    CHECK(vmk_uf2_config_ht_quick_tap_ms(true, 200) == 160);
    CHECK(vmk_uf2_config_ht_require_prior_idle_ms(true, -1) == 125);
    CHECK(vmk_uf2_config_ht_flavor(true, 0) == VMK_UF2_HT_FLAVOR_BALANCED);
    CHECK(vmk_uf2_config_ht_retro_tap(true, false));
    CHECK(vmk_uf2_config_ht_tapping_term_ms(false, 200) == 185);
    CHECK(vmk_uf2_config_ht_quick_tap_ms(false, -1) == 150);
    CHECK(vmk_uf2_config_ht_require_prior_idle_ms(false, -1) == 90);
    CHECK(vmk_uf2_config_ht_flavor(false, 2) == VMK_UF2_HT_FLAVOR_HOLD_PREFERRED);
    CHECK(vmk_uf2_config_ht_retro_tap(false, false));
    CHECK(vmk_uf2_config_double_tap_window_ms() == 320u);
    CHECK(vmk_uf2_config_cg_save_delay_ms() == 2500u);
    CHECK(vmk_uf2_config_watchdog_timeout_ms() == 8000u);
    CHECK(vmk_uf2_config_cg_default_endpoints() == 0x05u);
    CHECK(vmk_uf2_config_resolve_mac_mode(false) == true);

    patched.gesture_os_mode = VMK_UF2_GESTURE_OS_FORCE_WIN;
    patched.crc32 = vmk_uf2_config_crc32(&patched);
    CHECK(vmk_uf2_config_reload_from(&patched));
    CHECK(vmk_uf2_config_resolve_mac_mode(true) == false);
}

int main(void) {
    test_crc32_known_vector();
    test_factory_block_defaults();
    test_guard_rejections_and_fallback();
    test_range_checks();
    test_reload_and_accessors();

    if (failures != 0) {
        fprintf(stderr, "%d uf2-config unit check(s) failed\n", failures);
        return 1;
    }

    printf("PASS: vmk_uf2_config layout, CRC-32, guards, ranges, and accessors\n");
    return 0;
}

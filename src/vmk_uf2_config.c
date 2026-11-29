/* SPDX-License-Identifier: MIT */

/*
 * Flash-resident UF2 configuration block loader and validator for VMK Toucan 2.
 */

#include "vmk_uf2_config.h"

#include <string.h>

#if defined(__ZEPHYR__)
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define VMK_UF2_IS_CENTRAL                                                                         \
    (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
#define VMK_UF2_DEFAULT_WATCHDOG_FLAG                                                              \
    (IS_ENABLED(CONFIG_VMK_WATCHDOG) ? VMK_UF2_FEAT_WATCHDOG_ENABLED : 0u)
#define VMK_UF2_DEFAULT_DROP_ZERO_FLAG                                                             \
    (IS_ENABLED(CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL) ? VMK_UF2_FEAT_RELAY_DROP_ZERO_REL : 0u)
#define VMK_UF2_DEFAULT_CG_FLAG                                                                    \
    (IS_ENABLED(CONFIG_ZMK_CG_TOGGLE) ? VMK_UF2_FEAT_CG_TOGGLE_ENABLED : 0u)
#define VMK_UF2_DEFAULT_GUARD_FLAG                                                                 \
    (IS_ENABLED(CONFIG_VMK_SPLIT_DISCONNECT_GUARD) ? VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED : 0u)
#else
#ifndef IS_ENABLED
#define IS_ENABLED(x) (x)
#endif
#ifndef CONFIG_ZMK_SPLIT
#define CONFIG_ZMK_SPLIT 0
#endif
#ifndef CONFIG_ZMK_SPLIT_ROLE_CENTRAL
#define CONFIG_ZMK_SPLIT_ROLE_CENTRAL 1
#endif
#define VMK_UF2_IS_CENTRAL                                                                         \
    (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
#ifdef CONFIG_VMK_WATCHDOG
#define VMK_UF2_DEFAULT_WATCHDOG_FLAG                                                              \
    (IS_ENABLED(CONFIG_VMK_WATCHDOG) ? VMK_UF2_FEAT_WATCHDOG_ENABLED : 0u)
#else
#define VMK_UF2_DEFAULT_WATCHDOG_FLAG VMK_UF2_FEAT_WATCHDOG_ENABLED
#endif
#ifdef CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL
#define VMK_UF2_DEFAULT_DROP_ZERO_FLAG                                                             \
    (IS_ENABLED(CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL) ? VMK_UF2_FEAT_RELAY_DROP_ZERO_REL : 0u)
#else
#define VMK_UF2_DEFAULT_DROP_ZERO_FLAG                                                             \
    (VMK_UF2_IS_CENTRAL ? 0u : VMK_UF2_FEAT_RELAY_DROP_ZERO_REL)
#endif
#ifdef CONFIG_ZMK_CG_TOGGLE
#define VMK_UF2_DEFAULT_CG_FLAG                                                                    \
    (IS_ENABLED(CONFIG_ZMK_CG_TOGGLE) ? VMK_UF2_FEAT_CG_TOGGLE_ENABLED : 0u)
#else
#define VMK_UF2_DEFAULT_CG_FLAG VMK_UF2_FEAT_CG_TOGGLE_ENABLED
#endif
#ifdef CONFIG_VMK_SPLIT_DISCONNECT_GUARD
#define VMK_UF2_DEFAULT_GUARD_FLAG                                                                 \
    (IS_ENABLED(CONFIG_VMK_SPLIT_DISCONNECT_GUARD) ? VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED : 0u)
#else
#define VMK_UF2_DEFAULT_GUARD_FLAG                                                                 \
    (VMK_UF2_IS_CENTRAL ? VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED : 0u)
#endif
#endif

#if VMK_UF2_IS_CENTRAL
#define VMK_UF2_BUILD_ROLE VMK_UF2_ROLE_LEFT_CENTRAL
#else
#define VMK_UF2_BUILD_ROLE VMK_UF2_ROLE_RIGHT_PERIPHERAL
#endif

#ifdef CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS
#define VMK_UF2_DEFAULT_CG_SAVE_DELAY_MS ((uint16_t)CONFIG_ZMK_CG_TOGGLE_SAVE_DELAY_MS)
#else
#define VMK_UF2_DEFAULT_CG_SAVE_DELAY_MS 1000u
#endif

#ifdef CONFIG_VMK_WATCHDOG_TIMEOUT_MS
#define VMK_UF2_DEFAULT_WATCHDOG_TIMEOUT_MS ((uint16_t)CONFIG_VMK_WATCHDOG_TIMEOUT_MS)
#else
#define VMK_UF2_DEFAULT_WATCHDOG_TIMEOUT_MS 5000u
#endif

#define VMK_UF2_DEFAULT_CENTRAL_FLAGS                                                              \
    (VMK_UF2_DEFAULT_CG_FLAG | VMK_UF2_FEAT_DOUBLE_TAP_ENABLED |                                   \
     VMK_UF2_FEAT_DOUBLE_TAP_REQUIRE_CG | VMK_UF2_FEAT_ZOOM_MARKER_ENABLED |                       \
     VMK_UF2_DEFAULT_GUARD_FLAG | VMK_UF2_DEFAULT_WATCHDOG_FLAG)

#define VMK_UF2_DEFAULT_PERIPHERAL_FLAGS                                                           \
    (VMK_UF2_DEFAULT_WATCHDOG_FLAG | VMK_UF2_DEFAULT_DROP_ZERO_FLAG)

#if VMK_UF2_IS_CENTRAL
#define VMK_UF2_BUILD_FEATURE_FLAGS VMK_UF2_DEFAULT_CENTRAL_FLAGS
#else
#define VMK_UF2_BUILD_FEATURE_FLAGS VMK_UF2_DEFAULT_PERIPHERAL_FLAGS
#endif

#if defined(__ZEPHYR__)
#define VMK_UF2_BLOCK_ATTR __attribute__((used, section(".rodata.vmk_uf2_config"), aligned(8)))
#else
#define VMK_UF2_BLOCK_ATTR __attribute__((used, aligned(8)))
#endif

VMK_UF2_BLOCK_ATTR
const struct vmk_uf2_config vmk_uf2_config_block = {
    .magic_head = VMK_UF2_CONFIG_MAGIC_HEAD,
    .format_version = VMK_UF2_CONFIG_FORMAT_VERSION,
    .block_size = VMK_UF2_CONFIG_BLOCK_SIZE,
    .board_id = VMK_UF2_BOARD_ID_TOUCAN2_XIAO_BLE,
    .family_id = VMK_UF2_FAMILY_ID_NRF52840,
    .half_role = VMK_UF2_BUILD_ROLE,
    .schema_version = VMK_UF2_CONFIG_SCHEMA_VERSION,
    .fw_major = VMK_UF2_FW_MAJOR,
    .fw_minor = VMK_UF2_FW_MINOR,
    .fw_patch = VMK_UF2_FW_PATCH,
    .reserved_hdr = 0u,
    .board_tag = VMK_UF2_CONFIG_BOARD_TAG,
    .header_flags = 0u,
    .feature_flags = VMK_UF2_BUILD_FEATURE_FLAGS,
    .mt_tapping_term_ms = 200u,
    .mt_quick_tap_ms = 200,
    .mt_require_prior_idle_ms = -1,
    .lt_tapping_term_ms = 200u,
    .lt_quick_tap_ms = -1,
    .lt_require_prior_idle_ms = -1,
    .double_tap_window_ms = 250u,
    .cg_save_delay_ms = VMK_UF2_DEFAULT_CG_SAVE_DELAY_MS,
    .watchdog_timeout_ms = VMK_UF2_DEFAULT_WATCHDOG_TIMEOUT_MS,
    .mt_flavor = VMK_UF2_HT_FLAVOR_HOLD_PREFERRED,
    .lt_flavor = VMK_UF2_HT_FLAVOR_TAP_PREFERRED,
    .cg_default_endpoints = 0u,
    .gesture_os_mode = VMK_UF2_GESTURE_OS_FOLLOW_CG,
    .reserved = {0u},
    .crc32 = 0u,
    .magic_tail = VMK_UF2_CONFIG_MAGIC_TAIL,
};

static struct vmk_uf2_config vmk_uf2_config_active;
static bool vmk_uf2_config_initialized;
static enum vmk_uf2_config_status vmk_uf2_config_last_status = VMK_UF2_CFG_OK;

uint32_t vmk_uf2_config_crc32_bytes(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int bit = 0; bit < 8; bit++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

uint32_t vmk_uf2_config_crc32(const struct vmk_uf2_config *cfg) {
    return vmk_uf2_config_crc32_bytes((const uint8_t *)cfg,
                                      offsetof(struct vmk_uf2_config, crc32));
}

void vmk_uf2_config_defaults(struct vmk_uf2_config *out, uint16_t role) {
    if (out == NULL) {
        return;
    }

    memset(out, 0, sizeof(*out));
    memcpy(out->magic_head, VMK_UF2_CONFIG_MAGIC_HEAD, sizeof(out->magic_head));
    out->format_version = VMK_UF2_CONFIG_FORMAT_VERSION;
    out->block_size = VMK_UF2_CONFIG_BLOCK_SIZE;
    out->board_id = VMK_UF2_BOARD_ID_TOUCAN2_XIAO_BLE;
    out->family_id = VMK_UF2_FAMILY_ID_NRF52840;
    out->half_role = role;
    out->schema_version = VMK_UF2_CONFIG_SCHEMA_VERSION;
    out->fw_major = VMK_UF2_FW_MAJOR;
    out->fw_minor = VMK_UF2_FW_MINOR;
    out->fw_patch = VMK_UF2_FW_PATCH;
    out->reserved_hdr = 0u;
    memcpy(out->board_tag, VMK_UF2_CONFIG_BOARD_TAG, sizeof(VMK_UF2_CONFIG_BOARD_TAG));
    out->header_flags = 0u;
    out->feature_flags = (role == VMK_UF2_ROLE_RIGHT_PERIPHERAL)
                             ? VMK_UF2_DEFAULT_PERIPHERAL_FLAGS
                             : VMK_UF2_DEFAULT_CENTRAL_FLAGS;
    out->mt_tapping_term_ms = 200u;
    out->mt_quick_tap_ms = 200;
    out->mt_require_prior_idle_ms = -1;
    out->lt_tapping_term_ms = 200u;
    out->lt_quick_tap_ms = -1;
    out->lt_require_prior_idle_ms = -1;
    out->double_tap_window_ms = 250u;
    out->cg_save_delay_ms = VMK_UF2_DEFAULT_CG_SAVE_DELAY_MS;
    out->watchdog_timeout_ms = VMK_UF2_DEFAULT_WATCHDOG_TIMEOUT_MS;
    out->mt_flavor = VMK_UF2_HT_FLAVOR_HOLD_PREFERRED;
    out->lt_flavor = VMK_UF2_HT_FLAVOR_TAP_PREFERRED;
    out->cg_default_endpoints = 0u;
    out->gesture_os_mode = VMK_UF2_GESTURE_OS_FOLLOW_CG;
    out->crc32 = 0u;
    memcpy(out->magic_tail, VMK_UF2_CONFIG_MAGIC_TAIL, sizeof(out->magic_tail));
}

enum vmk_uf2_config_status vmk_uf2_config_validate(const struct vmk_uf2_config *cfg,
                                                   uint16_t expected_role) {
    static const char expected_head[8] = VMK_UF2_CONFIG_MAGIC_HEAD;
    static const char expected_tail[8] = VMK_UF2_CONFIG_MAGIC_TAIL;
    static const char expected_tag[16] = VMK_UF2_CONFIG_BOARD_TAG;

    if (cfg == NULL) {
        return VMK_UF2_CFG_ERR_NULL;
    }
    if (memcmp(cfg->magic_head, expected_head, sizeof(expected_head)) != 0 ||
        memcmp(cfg->magic_tail, expected_tail, sizeof(expected_tail)) != 0) {
        return VMK_UF2_CFG_ERR_MAGIC;
    }
    if (cfg->format_version != VMK_UF2_CONFIG_FORMAT_VERSION) {
        return VMK_UF2_CFG_ERR_FORMAT_VERSION;
    }
    if (cfg->block_size != VMK_UF2_CONFIG_BLOCK_SIZE) {
        return VMK_UF2_CFG_ERR_SIZE;
    }
    if (cfg->board_id != VMK_UF2_BOARD_ID_TOUCAN2_XIAO_BLE ||
        memcmp(cfg->board_tag, expected_tag, sizeof(expected_tag)) != 0) {
        return VMK_UF2_CFG_ERR_BOARD;
    }
    if (cfg->family_id != VMK_UF2_FAMILY_ID_NRF52840) {
        return VMK_UF2_CFG_ERR_FAMILY;
    }
    if (cfg->schema_version != VMK_UF2_CONFIG_SCHEMA_VERSION) {
        return VMK_UF2_CFG_ERR_SCHEMA_VERSION;
    }
    if ((cfg->half_role != VMK_UF2_ROLE_LEFT_CENTRAL &&
         cfg->half_role != VMK_UF2_ROLE_RIGHT_PERIPHERAL) ||
        (expected_role != 0u && cfg->half_role != expected_role)) {
        return VMK_UF2_CFG_ERR_ROLE;
    }

    const bool patched = (cfg->header_flags & VMK_UF2_HDR_FLAG_PATCHED) != 0u;
    if (patched || cfg->crc32 != 0u) {
        const uint32_t expected_crc = vmk_uf2_config_crc32(cfg);
        if (cfg->crc32 == 0u || cfg->crc32 != expected_crc) {
            return VMK_UF2_CFG_ERR_CRC;
        }
    }

    if (cfg->mt_tapping_term_ms < VMK_UF2_HT_TAPPING_TERM_MIN_MS ||
        cfg->mt_tapping_term_ms > VMK_UF2_HT_TAPPING_TERM_MAX_MS ||
        cfg->mt_quick_tap_ms < VMK_UF2_HT_QUICK_TAP_MIN_MS ||
        cfg->mt_quick_tap_ms > VMK_UF2_HT_QUICK_TAP_MAX_MS ||
        cfg->mt_require_prior_idle_ms < VMK_UF2_HT_PRIOR_IDLE_MIN_MS ||
        cfg->mt_require_prior_idle_ms > VMK_UF2_HT_PRIOR_IDLE_MAX_MS ||
        cfg->lt_tapping_term_ms < VMK_UF2_HT_TAPPING_TERM_MIN_MS ||
        cfg->lt_tapping_term_ms > VMK_UF2_HT_TAPPING_TERM_MAX_MS ||
        cfg->lt_quick_tap_ms < VMK_UF2_HT_QUICK_TAP_MIN_MS ||
        cfg->lt_quick_tap_ms > VMK_UF2_HT_QUICK_TAP_MAX_MS ||
        cfg->lt_require_prior_idle_ms < VMK_UF2_HT_PRIOR_IDLE_MIN_MS ||
        cfg->lt_require_prior_idle_ms > VMK_UF2_HT_PRIOR_IDLE_MAX_MS ||
        cfg->double_tap_window_ms < VMK_UF2_DOUBLE_TAP_WINDOW_MIN_MS ||
        cfg->double_tap_window_ms > VMK_UF2_DOUBLE_TAP_WINDOW_MAX_MS ||
        cfg->cg_save_delay_ms > VMK_UF2_CG_SAVE_DELAY_MAX_MS ||
        cfg->watchdog_timeout_ms < VMK_UF2_WATCHDOG_TIMEOUT_MIN_MS ||
        cfg->watchdog_timeout_ms > VMK_UF2_WATCHDOG_TIMEOUT_MAX_MS ||
        cfg->mt_flavor > VMK_UF2_HT_FLAVOR_TAP_UNLESS_INTERRUPTED ||
        cfg->lt_flavor > VMK_UF2_HT_FLAVOR_TAP_UNLESS_INTERRUPTED ||
        (cfg->cg_default_endpoints & ~VMK_UF2_CG_ENDPOINTS_MASK) != 0u ||
        cfg->gesture_os_mode > VMK_UF2_GESTURE_OS_FORCE_WIN) {
        return VMK_UF2_CFG_ERR_RANGE;
    }

    return VMK_UF2_CFG_OK;
}

bool vmk_uf2_config_load_from(const struct vmk_uf2_config *raw, uint16_t expected_role,
                              struct vmk_uf2_config *out,
                              enum vmk_uf2_config_status *status_out) {
    struct vmk_uf2_config copy;

    if (out == NULL) {
        if (status_out != NULL) {
            *status_out = VMK_UF2_CFG_ERR_NULL;
        }
        return false;
    }

    if (raw == NULL) {
        vmk_uf2_config_defaults(out, expected_role != 0u ? expected_role : VMK_UF2_BUILD_ROLE);
        if (status_out != NULL) {
            *status_out = VMK_UF2_CFG_ERR_NULL;
        }
        return false;
    }

    /* Volatile byte-by-byte read prevents compiler constant-folding of flash defaults. */
    const volatile uint8_t *src = (const volatile uint8_t *)raw;
    uint8_t *dst = (uint8_t *)&copy;
    for (size_t i = 0; i < sizeof(copy); i++) {
        dst[i] = src[i];
    }

    enum vmk_uf2_config_status st = vmk_uf2_config_validate(&copy, expected_role);
    if (status_out != NULL) {
        *status_out = st;
    }
    if (st != VMK_UF2_CFG_OK) {
        vmk_uf2_config_defaults(out, expected_role != 0u ? expected_role : VMK_UF2_BUILD_ROLE);
        return false;
    }

    *out = copy;
    return true;
}

bool vmk_uf2_config_reload_from(const struct vmk_uf2_config *raw) {
    bool ok = vmk_uf2_config_load_from(raw, VMK_UF2_BUILD_ROLE, &vmk_uf2_config_active,
                                       &vmk_uf2_config_last_status);
    vmk_uf2_config_initialized = true;
    return ok;
}

const struct vmk_uf2_config *vmk_uf2_config_get(void) {
    if (!vmk_uf2_config_initialized) {
        (void)vmk_uf2_config_reload_from(&vmk_uf2_config_block);
    }
    return &vmk_uf2_config_active;
}

enum vmk_uf2_config_status vmk_uf2_config_status(void) {
    (void)vmk_uf2_config_get();
    return vmk_uf2_config_last_status;
}

bool vmk_uf2_config_cg_toggle_enabled(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_CG_TOGGLE_ENABLED) != 0u;
}

uint16_t vmk_uf2_config_cg_save_delay_ms(void) {
    return vmk_uf2_config_get()->cg_save_delay_ms;
}

uint8_t vmk_uf2_config_cg_default_endpoints(void) {
    return vmk_uf2_config_get()->cg_default_endpoints & VMK_UF2_CG_ENDPOINTS_MASK;
}

bool vmk_uf2_config_double_tap_enabled(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_DOUBLE_TAP_ENABLED) != 0u;
}

bool vmk_uf2_config_double_tap_require_cg(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_DOUBLE_TAP_REQUIRE_CG) != 0u;
}

uint16_t vmk_uf2_config_double_tap_window_ms(void) {
    return vmk_uf2_config_get()->double_tap_window_ms;
}

bool vmk_uf2_config_zoom_marker_enabled(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_ZOOM_MARKER_ENABLED) != 0u;
}

bool vmk_uf2_config_resolve_mac_mode(bool cg_swap_enabled) {
    switch (vmk_uf2_config_get()->gesture_os_mode) {
    case VMK_UF2_GESTURE_OS_FORCE_MAC:
        return true;
    case VMK_UF2_GESTURE_OS_FORCE_WIN:
        return false;
    case VMK_UF2_GESTURE_OS_FOLLOW_CG:
    default:
        return cg_swap_enabled;
    }
}

bool vmk_uf2_config_disconnect_guard_enabled(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED) != 0u;
}

bool vmk_uf2_config_watchdog_enabled(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_WATCHDOG_ENABLED) != 0u;
}

uint16_t vmk_uf2_config_watchdog_timeout_ms(void) {
    return vmk_uf2_config_get()->watchdog_timeout_ms;
}

bool vmk_uf2_config_relay_drop_zero_rel(void) {
    return (vmk_uf2_config_get()->feature_flags & VMK_UF2_FEAT_RELAY_DROP_ZERO_REL) != 0u;
}

int vmk_uf2_config_ht_tapping_term_ms(bool is_mt, int fallback) {
    const struct vmk_uf2_config *cfg = vmk_uf2_config_get();
    (void)fallback;
    return (int)(is_mt ? cfg->mt_tapping_term_ms : cfg->lt_tapping_term_ms);
}

int vmk_uf2_config_ht_quick_tap_ms(bool is_mt, int fallback) {
    const struct vmk_uf2_config *cfg = vmk_uf2_config_get();
    (void)fallback;
    return (int)(is_mt ? cfg->mt_quick_tap_ms : cfg->lt_quick_tap_ms);
}

int vmk_uf2_config_ht_require_prior_idle_ms(bool is_mt, int fallback) {
    const struct vmk_uf2_config *cfg = vmk_uf2_config_get();
    (void)fallback;
    return (int)(is_mt ? cfg->mt_require_prior_idle_ms : cfg->lt_require_prior_idle_ms);
}

uint8_t vmk_uf2_config_ht_flavor(bool is_mt, uint8_t fallback) {
    const struct vmk_uf2_config *cfg = vmk_uf2_config_get();
    (void)fallback;
    return is_mt ? cfg->mt_flavor : cfg->lt_flavor;
}

bool vmk_uf2_config_ht_retro_tap(bool is_mt, bool fallback) {
    const struct vmk_uf2_config *cfg = vmk_uf2_config_get();
    (void)fallback;
    uint32_t bit = is_mt ? VMK_UF2_FEAT_MT_RETRO_TAP : VMK_UF2_FEAT_LT_RETRO_TAP;
    return (cfg->feature_flags & bit) != 0u;
}

#if defined(__ZEPHYR__)
static int vmk_uf2_config_sys_init(void) {
    bool ok = vmk_uf2_config_reload_from(&vmk_uf2_config_block);
    const struct vmk_uf2_config *cfg = vmk_uf2_config_get();
    if (ok) {
        LOG_INF("VMK UF2 config loaded (role=%u, patched=%d, flags=0x%08x)", cfg->half_role,
                (cfg->header_flags & VMK_UF2_HDR_FLAG_PATCHED) != 0u ? 1 : 0, cfg->feature_flags);
    } else {
        LOG_WRN("VMK UF2 config invalid (err=%d); using defaults", (int)vmk_uf2_config_last_status);
    }
    return 0;
}

SYS_INIT(vmk_uf2_config_sys_init, PRE_KERNEL_2, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT);
#endif

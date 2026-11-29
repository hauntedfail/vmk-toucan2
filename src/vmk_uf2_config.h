/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Flash-resident binary configuration block for browser-side UF2 patching
 * on the VMK Toucan 2 (ZMK v0.3.0 / seeeduino_xiao_ble / nRF52840).
 *
 * The block is stored in read-only flash (.rodata.vmk_uf2_config) as a
 * `const volatile` struct and copied byte-by-byte into RAM once at boot so
 * the compiler can never constant-fold fields away. An offline patcher
 * (VMK Studio) locates the single valid block in the UF2 flash image,
 * verifies format/schema/board/family/half guards, updates only the 96-byte
 * block with a fresh IEEE 802.3 CRC-32, and preserves every byte outside it.
 *
 * Pure C11 with no Zephyr headers so host unit tests compile it directly.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VMK_UF2_CONFIG_MAGIC_HEAD "VMKCFG1"
#define VMK_UF2_CONFIG_MAGIC_TAIL "1GFCKMV"
#define VMK_UF2_CONFIG_BOARD_TAG  "toucan2-xiao"

#define VMK_UF2_CONFIG_FORMAT_VERSION 1u
#define VMK_UF2_CONFIG_SCHEMA_VERSION 1u
#define VMK_UF2_CONFIG_BLOCK_SIZE     96u

#define VMK_UF2_BOARD_ID_TOUCAN2_XIAO_BLE 0x54434E32u /* "TCN2" */
#define VMK_UF2_FAMILY_ID_NRF52840        0xADA52840u

#define VMK_UF2_FW_MAJOR 1u
#define VMK_UF2_FW_MINOR 11u
#define VMK_UF2_FW_PATCH 0u

#define VMK_UF2_ROLE_LEFT_CENTRAL     1u
#define VMK_UF2_ROLE_RIGHT_PERIPHERAL 2u

/* Header flags (offset 44). */
#define VMK_UF2_HDR_FLAG_PATCHED (UINT32_C(1) << 0)

/* Feature flags (offset 48) — every bit has an active runtime consumer. */
#define VMK_UF2_FEAT_CG_TOGGLE_ENABLED        (UINT32_C(1) << 0)
#define VMK_UF2_FEAT_DOUBLE_TAP_ENABLED       (UINT32_C(1) << 1)
#define VMK_UF2_FEAT_DOUBLE_TAP_REQUIRE_CG    (UINT32_C(1) << 2)
#define VMK_UF2_FEAT_ZOOM_MARKER_ENABLED      (UINT32_C(1) << 3)
#define VMK_UF2_FEAT_DISCONNECT_GUARD_ENABLED (UINT32_C(1) << 4)
#define VMK_UF2_FEAT_MT_RETRO_TAP             (UINT32_C(1) << 5)
#define VMK_UF2_FEAT_LT_RETRO_TAP             (UINT32_C(1) << 6)
#define VMK_UF2_FEAT_WATCHDOG_ENABLED         (UINT32_C(1) << 7)
#define VMK_UF2_FEAT_RELAY_DROP_ZERO_REL      (UINT32_C(1) << 8)
#define VMK_UF2_FEAT_KNOWN_MASK               ((UINT32_C(1) << 9) - 1u)

/* OS shortcut resolution mode for cg_nav.c and cg_swipe.c. */
#define VMK_UF2_GESTURE_OS_FOLLOW_CG 0u
#define VMK_UF2_GESTURE_OS_FORCE_MAC 1u
#define VMK_UF2_GESTURE_OS_FORCE_WIN 2u

/* Hold-tap flavor indices matching ZMK's enum flavor in behavior_hold_tap_qmk.c. */
#define VMK_UF2_HT_FLAVOR_HOLD_PREFERRED         0u
#define VMK_UF2_HT_FLAVOR_BALANCED               1u
#define VMK_UF2_HT_FLAVOR_TAP_PREFERRED          2u
#define VMK_UF2_HT_FLAVOR_TAP_UNLESS_INTERRUPTED 3u

/* Valid parameter ranges (shared between firmware validation and Studio UI). */
#define VMK_UF2_HT_TAPPING_TERM_MIN_MS     50u
#define VMK_UF2_HT_TAPPING_TERM_MAX_MS     1000u
#define VMK_UF2_HT_QUICK_TAP_MIN_MS        (-1)
#define VMK_UF2_HT_QUICK_TAP_MAX_MS        1000
#define VMK_UF2_HT_PRIOR_IDLE_MIN_MS       (-1)
#define VMK_UF2_HT_PRIOR_IDLE_MAX_MS       1000
#define VMK_UF2_DOUBLE_TAP_WINDOW_MIN_MS   50u
#define VMK_UF2_DOUBLE_TAP_WINDOW_MAX_MS   1000u
#define VMK_UF2_CG_SAVE_DELAY_MAX_MS       60000u
#define VMK_UF2_WATCHDOG_TIMEOUT_MIN_MS    1000u
#define VMK_UF2_WATCHDOG_TIMEOUT_MAX_MS    30000u
#define VMK_UF2_CG_ENDPOINTS_MASK          0x3Fu /* 6 endpoints: USB + BLE 0..4 */

/* Little-endian fixed-layout configuration block (exact 96 bytes). */
struct __attribute__((packed)) vmk_uf2_config {
    char magic_head[8];               /* 0..7   "VMKCFG1\0" */
    uint16_t format_version;          /* 8..9   1 */
    uint16_t block_size;              /* 10..11 96 */
    uint32_t board_id;                /* 12..15 0x54434E32 ("TCN2") */
    uint32_t family_id;               /* 16..19 0xADA52840 (nRF52840) */
    uint16_t half_role;               /* 20..21 1=left/central, 2=right/peripheral */
    uint16_t schema_version;          /* 22..23 1 */
    uint8_t fw_major;                 /* 24 */
    uint8_t fw_minor;                 /* 25 */
    uint8_t fw_patch;                 /* 26 */
    uint8_t reserved_hdr;             /* 27 */
    char board_tag[16];               /* 28..43 "toucan2-xiao\0\0\0\0" */
    uint32_t header_flags;            /* 44..47 bit 0 = patched */
    uint32_t feature_flags;           /* 48..51 VMK_UF2_FEAT_* */
    uint16_t mt_tapping_term_ms;      /* 52..53 &mt tapping-term-ms */
    int16_t mt_quick_tap_ms;          /* 54..55 &mt quick-tap-ms (-1 = off) */
    int16_t mt_require_prior_idle_ms; /* 56..57 &mt require-prior-idle-ms (-1 = off) */
    uint16_t lt_tapping_term_ms;      /* 58..59 &lt tapping-term-ms */
    int16_t lt_quick_tap_ms;          /* 60..61 &lt quick-tap-ms (-1 = off) */
    int16_t lt_require_prior_idle_ms; /* 62..63 &lt require-prior-idle-ms (-1 = off) */
    uint16_t double_tap_window_ms;    /* 64..65 two_finger_double_tap window-ms */
    uint16_t cg_save_delay_ms;        /* 66..67 cg_toggle save debounce ms */
    uint16_t watchdog_timeout_ms;     /* 68..69 hardware WDT timeout ms (both halves) */
    uint8_t mt_flavor;                /* 70     &mt flavor (0..3) */
    uint8_t lt_flavor;                /* 71     &lt flavor (0..3) */
    uint8_t cg_default_endpoints;     /* 72     initial CG swap mask (bits 0..5) */
    uint8_t gesture_os_mode;          /* 73     0=follow CG, 1=force Mac, 2=force Win */
    uint8_t reserved[10];             /* 74..83 reserved (zero) */
    uint32_t crc32;                   /* 84..87 IEEE 802.3 CRC-32 of bytes [0..84) */
    char magic_tail[8];               /* 88..95 "1GFCKMV\0" */
};

_Static_assert(sizeof(struct vmk_uf2_config) == VMK_UF2_CONFIG_BLOCK_SIZE,
               "vmk_uf2_config must be exactly 96 bytes");
_Static_assert(offsetof(struct vmk_uf2_config, board_tag) == 28, "board_tag offset");
_Static_assert(offsetof(struct vmk_uf2_config, header_flags) == 44, "header_flags offset");
_Static_assert(offsetof(struct vmk_uf2_config, feature_flags) == 48, "feature_flags offset");
_Static_assert(offsetof(struct vmk_uf2_config, mt_tapping_term_ms) == 52, "mt_tapping_term_ms offset");
_Static_assert(offsetof(struct vmk_uf2_config, watchdog_timeout_ms) == 68, "watchdog_timeout_ms offset");
_Static_assert(offsetof(struct vmk_uf2_config, crc32) == 84, "crc32 offset");
_Static_assert(offsetof(struct vmk_uf2_config, magic_tail) == 88, "magic_tail offset");

enum vmk_uf2_config_status {
    VMK_UF2_CFG_OK = 0,
    VMK_UF2_CFG_ERR_NULL,
    VMK_UF2_CFG_ERR_MAGIC,
    VMK_UF2_CFG_ERR_FORMAT_VERSION,
    VMK_UF2_CFG_ERR_SCHEMA_VERSION,
    VMK_UF2_CFG_ERR_SIZE,
    VMK_UF2_CFG_ERR_BOARD,
    VMK_UF2_CFG_ERR_FAMILY,
    VMK_UF2_CFG_ERR_ROLE,
    VMK_UF2_CFG_ERR_CRC,
    VMK_UF2_CFG_ERR_RANGE,
};

/* Flash-resident block located in .rodata.vmk_uf2_config. */
extern const struct vmk_uf2_config vmk_uf2_config_block;

/* Pure CRC / validation / load helpers (also exercised directly by host tests). */
uint32_t vmk_uf2_config_crc32_bytes(const uint8_t *data, size_t len);
uint32_t vmk_uf2_config_crc32(const struct vmk_uf2_config *cfg);
void vmk_uf2_config_defaults(struct vmk_uf2_config *out, uint16_t role);
enum vmk_uf2_config_status vmk_uf2_config_validate(const struct vmk_uf2_config *cfg,
                                                   uint16_t expected_role);
bool vmk_uf2_config_load_from(const struct vmk_uf2_config *raw, uint16_t expected_role,
                              struct vmk_uf2_config *out,
                              enum vmk_uf2_config_status *status_out);

/* Active runtime configuration accessors. */
bool vmk_uf2_config_reload_from(const struct vmk_uf2_config *raw);
const struct vmk_uf2_config *vmk_uf2_config_get(void);
enum vmk_uf2_config_status vmk_uf2_config_status(void);

bool vmk_uf2_config_cg_toggle_enabled(void);
uint16_t vmk_uf2_config_cg_save_delay_ms(void);
uint8_t vmk_uf2_config_cg_default_endpoints(void);

bool vmk_uf2_config_double_tap_enabled(void);
bool vmk_uf2_config_double_tap_require_cg(void);
uint16_t vmk_uf2_config_double_tap_window_ms(void);

bool vmk_uf2_config_zoom_marker_enabled(void);
bool vmk_uf2_config_resolve_mac_mode(bool cg_swap_enabled);

bool vmk_uf2_config_disconnect_guard_enabled(void);

bool vmk_uf2_config_watchdog_enabled(void);
uint16_t vmk_uf2_config_watchdog_timeout_ms(void);

bool vmk_uf2_config_relay_drop_zero_rel(void);

int vmk_uf2_config_ht_tapping_term_ms(bool is_mt, int fallback);
int vmk_uf2_config_ht_quick_tap_ms(bool is_mt, int fallback);
int vmk_uf2_config_ht_require_prior_idle_ms(bool is_mt, int fallback);
uint8_t vmk_uf2_config_ht_flavor(bool is_mt, uint8_t fallback);
bool vmk_uf2_config_ht_retro_tap(bool is_mt, bool fallback);

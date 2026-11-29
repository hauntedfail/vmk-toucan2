/* SPDX-License-Identifier: MIT */
/*
 * Host consumer test: verifies src/vmk_watchdog.c consumes
 * VMK_UF2_FEAT_WATCHDOG_ENABLED and watchdog_timeout_ms from the UF2 block.
 */

#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CONFIG_ZMK_LOG_LEVEL 4
#define CONFIG_VMK_WATCHDOG 1
#define CONFIG_VMK_WATCHDOG_TIMEOUT_MS 5000
#define CONFIG_VMK_UF2_CONFIG 1
#define CONFIG_APPLICATION_INIT_PRIORITY 90
#define IS_ENABLED(x) (x)
#define ARG_UNUSED(x) (void)(x)
#define BUILD_ASSERT(cond, ...) _Static_assert(cond, "" __VA_ARGS__)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_INF(...)
#define LOG_WRN(...)
#define LOG_ERR(...)

#define DT_NODELABEL(x) x
#define DT_NODE_HAS_STATUS(node, st) 1
#define DEVICE_DT_GET(node) (&host_wdt_device)

struct device {
    int ready;
};
static const struct device host_wdt_device = {.ready = 1};
static inline bool device_is_ready(const struct device *dev) { return dev != NULL && dev->ready; }

#define WDT_FLAG_RESET_SOC (1u << 0)
#define WDT_OPT_PAUSE_IN_SLEEP (1u << 0)
#define WDT_OPT_PAUSE_HALTED_BY_DBG (1u << 1)

struct wdt_window {
    uint32_t min;
    uint32_t max;
};
struct wdt_timeout_cfg {
    struct wdt_window window;
    void (*callback)(const struct device *, int);
    uint8_t flags;
};

struct k_work {
    void (*handler)(struct k_work *);
};
struct k_work_delayable {
    struct k_work work;
};
typedef int64_t k_timeout_t;
#define K_MSEC(ms) ((k_timeout_t)(ms))
#define K_WORK_DELAYABLE_DEFINE(name, cb) struct k_work_delayable name = {.work = {.handler = cb}}
#define SYS_INIT(fn, lvl, prio) static int (*const host_wdt_sys_init)(void) = fn

static int wdt_install_calls;
static uint32_t wdt_last_timeout_ms;
static int wdt_setup_calls;
static int wdt_feed_calls;
static int64_t last_schedule_ms;

static int wdt_install_timeout(const struct device *dev, const struct wdt_timeout_cfg *cfg) {
    (void)dev;
    wdt_install_calls++;
    wdt_last_timeout_ms = cfg->window.max;
    return 0;
}
static int wdt_setup(const struct device *dev, uint8_t options) {
    (void)dev;
    (void)options;
    wdt_setup_calls++;
    return 0;
}
static int wdt_feed(const struct device *dev, int channel) {
    (void)dev;
    (void)channel;
    wdt_feed_calls++;
    return 0;
}
static int k_work_schedule(struct k_work_delayable *dwork, k_timeout_t delay) {
    (void)dwork;
    last_schedule_ms = delay;
    return 0;
}

#include "../../src/vmk_watchdog.c"

static int failures;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                        \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void) {
    struct vmk_uf2_config cfg;

    /* 1. Disabled via UF2 config: watchdog must not arm. */
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    cfg.feature_flags &= ~VMK_UF2_FEAT_WATCHDOG_ENABLED;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_reload_from(&cfg));

    CHECK(host_wdt_sys_init() == 0);
    CHECK(wdt_install_calls == 0);
    CHECK(wdt_setup_calls == 0);

    /* 2. Enabled with patched timeout 9000 ms: arms with 9000 ms and feeds at 4500 ms. */
    vmk_uf2_config_defaults(&cfg, VMK_UF2_ROLE_LEFT_CENTRAL);
    cfg.header_flags |= VMK_UF2_HDR_FLAG_PATCHED;
    cfg.feature_flags |= VMK_UF2_FEAT_WATCHDOG_ENABLED;
    cfg.watchdog_timeout_ms = 9000u;
    cfg.crc32 = vmk_uf2_config_crc32(&cfg);
    CHECK(vmk_uf2_config_reload_from(&cfg));

    CHECK(host_wdt_sys_init() == 0);
    CHECK(wdt_install_calls == 1);
    CHECK(wdt_setup_calls == 1);
    CHECK(wdt_last_timeout_ms == 9000u);
    CHECK(last_schedule_ms == 4500);

    vmk_wdt_feed_work_cb(&vmk_wdt_feed_work.work);
    CHECK(wdt_feed_calls == 1);
    CHECK(last_schedule_ms == 4500);

    if (failures != 0) {
        fprintf(stderr, "%d watchdog UF2 consumer check(s) failed\n", failures);
        return 1;
    }
    printf("PASS: vmk_watchdog consumes UF2 config (enabled + timeout_ms)\n");
    return 0;
}

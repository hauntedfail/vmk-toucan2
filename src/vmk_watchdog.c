/* SPDX-License-Identifier: MIT */

/*
 * Hardware watchdog feeder for VMK Toucan 2.
 *
 * Enables the nRF52840 hardware WDT with WDT_OPT_PAUSE_IN_SLEEP so normal
 * idle and deep sleep do not trigger spurious resets, while a genuine system
 * workqueue deadlock resets the half automatically instead of hanging until
 * a manual power cycle.
 */

#include <zephyr/device.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
#include "vmk_uf2_config.h"
#endif

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define VMK_WDT_NODE DT_NODELABEL(wdt0)
#define VMK_WDT_TIMEOUT_MS CONFIG_VMK_WATCHDOG_TIMEOUT_MS
#define VMK_WDT_FEED_INTERVAL_MS (VMK_WDT_TIMEOUT_MS / 2)

BUILD_ASSERT(DT_NODE_HAS_STATUS(VMK_WDT_NODE, okay), "wdt0 node must be enabled for VMK_WATCHDOG");
BUILD_ASSERT(VMK_WDT_FEED_INTERVAL_MS > 0, "VMK_WATCHDOG_TIMEOUT_MS must be at least 2 ms");

static const struct device *const wdt_dev = DEVICE_DT_GET(VMK_WDT_NODE);
static int wdt_channel_id = -1;
static uint32_t wdt_feed_interval_ms = VMK_WDT_FEED_INTERVAL_MS;

static void vmk_wdt_feed_work_cb(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(vmk_wdt_feed_work, vmk_wdt_feed_work_cb);

static void vmk_wdt_feed_work_cb(struct k_work *work) {
    ARG_UNUSED(work);

    if (wdt_channel_id >= 0) {
        int err = wdt_feed(wdt_dev, wdt_channel_id);
        if (err < 0) {
            LOG_ERR("VMK watchdog feed failed (%d)", err);
        }
    }

    (void)k_work_schedule(&vmk_wdt_feed_work, K_MSEC(wdt_feed_interval_ms));
}

static int vmk_watchdog_init(void) {
#if defined(CONFIG_VMK_UF2_CONFIG) && (CONFIG_VMK_UF2_CONFIG)
    if (!vmk_uf2_config_watchdog_enabled()) {
        LOG_INF("VMK hardware watchdog disabled by UF2 config");
        return 0;
    }
    const uint32_t timeout_ms = vmk_uf2_config_watchdog_timeout_ms();
#else
    const uint32_t timeout_ms = VMK_WDT_TIMEOUT_MS;
#endif

    if (!device_is_ready(wdt_dev)) {
        LOG_ERR("VMK watchdog device not ready");
        return -ENODEV;
    }

    const struct wdt_timeout_cfg cfg = {
        .window = {.min = 0U, .max = timeout_ms},
        .callback = NULL,
        .flags = WDT_FLAG_RESET_SOC,
    };

    int channel = wdt_install_timeout(wdt_dev, &cfg);
    if (channel < 0) {
        LOG_ERR("VMK watchdog install timeout failed (%d)", channel);
        return channel;
    }

    int err = wdt_setup(wdt_dev, WDT_OPT_PAUSE_IN_SLEEP | WDT_OPT_PAUSE_HALTED_BY_DBG);
    if (err < 0) {
        LOG_ERR("VMK watchdog setup failed (%d)", err);
        return err;
    }

    wdt_channel_id = channel;
    wdt_feed_interval_ms = timeout_ms / 2U;
    (void)k_work_schedule(&vmk_wdt_feed_work, K_MSEC(wdt_feed_interval_ms));
    LOG_INF("VMK hardware watchdog enabled (timeout=%u ms, feed=%u ms)", timeout_ms,
            wdt_feed_interval_ms);
    return 0;
}

SYS_INIT(vmk_watchdog_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

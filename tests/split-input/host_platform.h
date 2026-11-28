/* SPDX-License-Identifier: MIT */
#pragma once

/*
 * Minimal host ABI for the real src/split_input_relay.c. It is force-included
 * by scripts/test-split-input.sh; the production #include lines resolve to
 * empty files. The relay itself is not re-implemented.
 */
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CONFIG_ZMK_LOG_LEVEL 4
#define CONFIG_TOUCAN_SPLIT_INPUT_RELAY_QUEUE_SIZE 8
#define CONFIG_TOUCAN_SPLIT_INPUT_RELAY_STACK_SIZE 1536
#define CONFIG_VMK_SPLIT_INPUT_DROP_ZERO_REL 1
#define CONFIG_ZMK_SPLIT_BLE_PERIPHERAL_PRIORITY 5
#define CONFIG_KERNEL_INIT_PRIORITY_DEFAULT 40
#define IS_ENABLED(x) (x)
#define ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))
#define BUILD_ASSERT(condition, ...) _Static_assert(condition, "" __VA_ARGS__)

#define LOG_MODULE_DECLARE(...)
#define LOG_DBG(...)
#define LOG_WRN(...) host_log_warning()
#define LOG_ERR(...) host_log_warning()
void host_log_warning(void);

#define INPUT_EV_KEY 0x01
#define INPUT_EV_REL 0x02

/* Spinlock: the test checks that it is never taken twice or left held. */
struct k_spinlock {
    int held;
};
typedef int k_spinlock_key_t;
k_spinlock_key_t k_spin_lock(struct k_spinlock *lock);
void k_spin_unlock(struct k_spinlock *lock, k_spinlock_key_t key);

/* Work queues: the test decides when the relay's thread runs. */
struct k_work {
    void (*handler)(struct k_work *work);
};
#define K_WORK_DEFINE(_name, _handler) struct k_work _name = {.handler = _handler}
struct k_work_q {
    bool started;
};
struct k_work_queue_config {
    const char *name;
};
typedef char k_thread_stack_t;
#define K_THREAD_STACK_DEFINE(_name, _size) static k_thread_stack_t _name[_size]
#define K_THREAD_STACK_SIZEOF(_name) sizeof(_name)
void k_work_queue_start(struct k_work_q *queue, k_thread_stack_t *stack, size_t stack_size,
                        int priority, const struct k_work_queue_config *config);
int k_work_submit_to_queue(struct k_work_q *queue, struct k_work *work);

#define SYS_INIT(_fn, _level, _priority) static int (*const host_sys_init)(void) = _fn

/* The split transport event, as far as the relay looks at it. The layout is
 * that of ZMK's zmk/split/transport/types.h. */
enum zmk_split_transport_peripheral_event_type {
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_KEY_POSITION_EVENT,
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_SENSOR_EVENT,
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_INPUT_EVENT,
    ZMK_SPLIT_TRANSPORT_PERIPHERAL_EVENT_TYPE_BATTERY_EVENT,
};

struct zmk_split_transport_peripheral_event {
    enum zmk_split_transport_peripheral_event_type type;

    union {
        struct {
            uint8_t position;
            uint8_t pressed;
        } key_position_event;

        struct {
            uint8_t reg;
            uint8_t sync;
            uint8_t type;
            uint16_t code;
            int32_t value;
        } input_event;

        struct {
            uint8_t level;
        } battery_event;
    } data;
} __attribute__((packed));

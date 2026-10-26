#pragma once

/* Minimal stand-in for <zmk/hid.h> used by the host unit tests. */

#include <stdint.h>

struct zmk_hid_keyboard_report_body {
    uint8_t modifiers;
    uint8_t _reserved;
    uint8_t keys[6];
} __attribute__((packed));

struct zmk_hid_keyboard_report {
    uint8_t report_id;
    struct zmk_hid_keyboard_report_body body;
} __attribute__((packed));

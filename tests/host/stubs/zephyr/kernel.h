#pragma once

/* Minimal stand-in for <zephyr/kernel.h> used by the host unit tests. */

#include <stdbool.h>
#include <stdint.h>

#define IS_ENABLED(config_macro) (config_macro)

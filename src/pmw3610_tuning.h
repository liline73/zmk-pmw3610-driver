/*
 * Copyright (c) 2025 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <zephyr/kernel.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Accepted as param1 of the zmk,behavior-pmw3610-tune behavior. The numbers are
 * part of the keymap ABI and must stay stable. */
enum pmw3610_tune_action {
    PMW3610_TUNE_CPI_UP = 0,
    PMW3610_TUNE_CPI_DOWN = 1,
    PMW3610_TUNE_DIV_UP = 2,
    PMW3610_TUNE_DIV_DOWN = 3,
    PMW3610_TUNE_TIMEOUT_UP = 4,
    PMW3610_TUNE_TIMEOUT_DOWN = 5,
    PMW3610_TUNE_THRESHOLD_UP = 6,
    PMW3610_TUNE_THRESHOLD_DOWN = 7,
    PMW3610_TUNE_SCROLL_TICK_UP = 8,
    PMW3610_TUNE_SCROLL_TICK_DOWN = 9,
    PMW3610_TUNE_SAVE = 10,
    PMW3610_TUNE_RESET = 11,
    PMW3610_TUNE_REPORT = 12,
};

#if IS_ENABLED(CONFIG_PMW3610_RUNTIME_TUNING)

/* Field widths are also the on-flash widths: this struct is mirrored by the
 * versioned blob stored under the "pmw3610/tune" settings key. */
struct pmw3610_tuning {
    uint16_t cpi;
    uint8_t cpi_dividor;
    uint16_t automouse_timeout_ms;
    uint8_t movement_threshold;
    uint8_t scroll_tick;
};

extern struct pmw3610_tuning pmw3610_tuning_state;

static inline uint32_t pmw3610_tuning_cpi(void) { return pmw3610_tuning_state.cpi; }

static inline int32_t pmw3610_tuning_cpi_dividor(void) { return pmw3610_tuning_state.cpi_dividor; }

static inline uint32_t pmw3610_tuning_automouse_timeout_ms(void) {
    return pmw3610_tuning_state.automouse_timeout_ms;
}

static inline int32_t pmw3610_tuning_movement_threshold(void) {
    return pmw3610_tuning_state.movement_threshold;
}

static inline int32_t pmw3610_tuning_scroll_tick(void) { return pmw3610_tuning_state.scroll_tick; }

/* Runs one enum pmw3610_tune_action. Returns 0 or a negative errno. */
int pmw3610_tuning_run_action(uint32_t action);

/* Defined in pmw3610.c. Drops the cached CPI so the next poll re-applies it from
 * the sensor's own work context; the caller never touches SPI. */
void pmw3610_tuning_refresh_cpi(void);

#else /* !CONFIG_PMW3610_RUNTIME_TUNING */

/* Constant folds back to the Kconfig value, so a build without runtime tuning
 * keeps the code the driver had before the accessors were introduced. */

static inline uint32_t pmw3610_tuning_cpi(void) { return CONFIG_PMW3610_CPI; }

static inline int32_t pmw3610_tuning_cpi_dividor(void) { return CONFIG_PMW3610_CPI_DIVIDOR; }

static inline uint32_t pmw3610_tuning_automouse_timeout_ms(void) {
    return CONFIG_PMW3610_AUTOMOUSE_TIMEOUT_MS;
}

static inline int32_t pmw3610_tuning_movement_threshold(void) {
    return CONFIG_PMW3610_MOVEMENT_THRESHOLD;
}

static inline int32_t pmw3610_tuning_scroll_tick(void) { return CONFIG_PMW3610_SCROLL_TICK; }

#endif /* IS_ENABLED(CONFIG_PMW3610_RUNTIME_TUNING) */

#ifdef __cplusplus
}
#endif

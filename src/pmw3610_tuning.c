/*
 * Copyright (c) 2025 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>

#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/keys.h>

#include "pmw3610_tuning.h"

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(pmw3610, CONFIG_INPUT_LOG_LEVEL);

/* settings_register() only exists when the dynamic handler list is compiled in,
 * so persistence needs both symbols. Without them the values stay volatile and
 * the SAVE action reports -ENOTSUP instead of failing to link. */
#if IS_ENABLED(CONFIG_SETTINGS) && IS_ENABLED(CONFIG_SETTINGS_DYNAMIC_HANDLERS)
#define PMW3610_TUNING_PERSISTENCE 1
#include <zephyr/settings/settings.h>
#else
#define PMW3610_TUNING_PERSISTENCE 0
#endif

#define TUNING_SETTINGS_SUBTREE "pmw3610"
#define TUNING_SETTINGS_KEY TUNING_SETTINGS_SUBTREE "/tune"
#define TUNING_SETTINGS_LEAF "tune"
#define TUNING_BLOB_VERSION 1U

/* The RES_STEP register holds the resolution in units of 200 cpi, so a finer
 * step would report a value the sensor cannot hold. */
#define TUNING_CPI_MIN 200
#define TUNING_CPI_MAX 3200
#define TUNING_CPI_STEP 200

#define TUNING_DIV_MIN 1
#define TUNING_DIV_MAX 8
#define TUNING_DIV_STEP 1

#define TUNING_TIMEOUT_MIN 100
#define TUNING_TIMEOUT_MAX 1500
#define TUNING_TIMEOUT_STEP 50

#define TUNING_THRESHOLD_MIN 0
#define TUNING_THRESHOLD_MAX 30
#define TUNING_THRESHOLD_STEP 1

#define TUNING_SCROLL_TICK_MIN 4
#define TUNING_SCROLL_TICK_MAX 128
#define TUNING_SCROLL_TICK_STEP 4

#define TUNING_DEFAULTS                                                                            \
    {                                                                                              \
        .cpi = CONFIG_PMW3610_CPI,                                                                 \
        .cpi_dividor = CONFIG_PMW3610_CPI_DIVIDOR,                                                 \
        .automouse_timeout_ms = CONFIG_PMW3610_AUTOMOUSE_TIMEOUT_MS,                               \
        .movement_threshold = CONFIG_PMW3610_MOVEMENT_THRESHOLD,                                   \
        .scroll_tick = CONFIG_PMW3610_SCROLL_TICK,                                                 \
    }

/* The Kconfig values seed the runtime state, so they have to fit its fields. */
BUILD_ASSERT(CONFIG_PMW3610_CPI <= UINT16_MAX, "CONFIG_PMW3610_CPI does not fit the tuning field");
BUILD_ASSERT(CONFIG_PMW3610_CPI_DIVIDOR <= UINT8_MAX,
             "CONFIG_PMW3610_CPI_DIVIDOR does not fit the tuning field");
BUILD_ASSERT(CONFIG_PMW3610_AUTOMOUSE_TIMEOUT_MS <= UINT16_MAX,
             "CONFIG_PMW3610_AUTOMOUSE_TIMEOUT_MS does not fit the tuning field");
BUILD_ASSERT(CONFIG_PMW3610_MOVEMENT_THRESHOLD <= UINT8_MAX,
             "CONFIG_PMW3610_MOVEMENT_THRESHOLD does not fit the tuning field");
BUILD_ASSERT(CONFIG_PMW3610_SCROLL_TICK <= UINT8_MAX,
             "CONFIG_PMW3610_SCROLL_TICK does not fit the tuning field");

struct pmw3610_tuning pmw3610_tuning_state = TUNING_DEFAULTS;

static const struct pmw3610_tuning tuning_defaults = TUNING_DEFAULTS;

/* True while the values in RAM are the ones on flash. */
static bool tuning_persisted;

static uint32_t step_clamped(uint32_t value, int32_t delta, uint32_t min, uint32_t max) {
    int64_t next = (int64_t)value + delta;

    if (next < (int64_t)min) {
        next = min;
    } else if (next > (int64_t)max) {
        next = max;
    }

    return (uint32_t)next;
}

static void tuning_log(const char *what) {
    LOG_INF("PMW3610 tuning %s: cpi=%u div=%u timeout=%ums threshold=%u scroll_tick=%u", what,
            pmw3610_tuning_state.cpi, pmw3610_tuning_state.cpi_dividor,
            pmw3610_tuning_state.automouse_timeout_ms, pmw3610_tuning_state.movement_threshold,
            pmw3610_tuning_state.scroll_tick);
}

//////// Persistence //////////

#if PMW3610_TUNING_PERSISTENCE

struct pmw3610_tuning_blob {
    uint8_t version;
    uint16_t cpi;
    uint8_t cpi_dividor;
    uint16_t automouse_timeout_ms;
    uint8_t movement_threshold;
    uint8_t scroll_tick;
} __packed;

static void tuning_save_work_handler(struct k_work *work) {
    const struct pmw3610_tuning_blob blob = {
        .version = TUNING_BLOB_VERSION,
        .cpi = pmw3610_tuning_state.cpi,
        .cpi_dividor = pmw3610_tuning_state.cpi_dividor,
        .automouse_timeout_ms = pmw3610_tuning_state.automouse_timeout_ms,
        .movement_threshold = pmw3610_tuning_state.movement_threshold,
        .scroll_tick = pmw3610_tuning_state.scroll_tick,
    };

    int err = settings_save_one(TUNING_SETTINGS_KEY, &blob, sizeof(blob));
    if (err) {
        LOG_ERR("Failed to save PMW3610 tuning (%d)", err);
        return;
    }

    tuning_persisted = true;
    tuning_log("saved");
}

/* The flash write is pushed off the keymap thread so a stall cannot delay key
 * processing or the sensor's own work item. */
static K_WORK_DEFINE(tuning_save_work, tuning_save_work_handler);

static int tuning_settings_set(const char *key, size_t len, settings_read_cb read_cb,
                               void *cb_arg) {
    const char *next;

    if (!settings_name_steq(key, TUNING_SETTINGS_LEAF, &next) || next != NULL) {
        return -ENOENT;
    }

    struct pmw3610_tuning_blob blob;

    if (len != sizeof(blob)) {
        LOG_ERR("Stored PMW3610 tuning has size %u, expected %u", (unsigned int)len,
                (unsigned int)sizeof(blob));
        return -EINVAL;
    }

    ssize_t rc = read_cb(cb_arg, &blob, sizeof(blob));
    if (rc < 0) {
        LOG_ERR("Failed to read stored PMW3610 tuning (%d)", (int)rc);
        return (int)rc;
    }

    if (rc != (ssize_t)sizeof(blob)) {
        return -EINVAL;
    }

    if (blob.version != TUNING_BLOB_VERSION) {
        LOG_WRN("Ignoring PMW3610 tuning of version %u", blob.version);
        return 0;
    }

    /* Flash content is untrusted: a value outside the action range would make the
     * dividor zero or the CPI unwritable. */
    pmw3610_tuning_state.cpi = step_clamped(blob.cpi, 0, TUNING_CPI_MIN, TUNING_CPI_MAX);
    pmw3610_tuning_state.cpi_dividor =
        step_clamped(blob.cpi_dividor, 0, TUNING_DIV_MIN, TUNING_DIV_MAX);
    pmw3610_tuning_state.automouse_timeout_ms =
        step_clamped(blob.automouse_timeout_ms, 0, TUNING_TIMEOUT_MIN, TUNING_TIMEOUT_MAX);
    pmw3610_tuning_state.movement_threshold =
        step_clamped(blob.movement_threshold, 0, TUNING_THRESHOLD_MIN, TUNING_THRESHOLD_MAX);
    pmw3610_tuning_state.scroll_tick =
        step_clamped(blob.scroll_tick, 0, TUNING_SCROLL_TICK_MIN, TUNING_SCROLL_TICK_MAX);

    tuning_persisted = true;
    pmw3610_tuning_refresh_cpi();
    tuning_log("loaded");

    return 0;
}

static struct settings_handler tuning_settings_handler = {
    .name = TUNING_SETTINGS_SUBTREE,
    .h_set = tuning_settings_set,
};

/* ZMK calls settings_subsys_init()/settings_load() from main(), which runs after
 * every init level, so the subtree is pulled in here to beat the sensor's async
 * configure step. settings_subsys_init() is idempotent and the later
 * settings_load() simply replays the same values. */
static int pmw3610_tuning_init(void) {
    int err = settings_subsys_init();
    if (err) {
        LOG_ERR("Failed to init settings subsystem for PMW3610 tuning (%d)", err);
        return 0;
    }

    err = settings_register(&tuning_settings_handler);
    if (err) {
        LOG_ERR("Failed to register PMW3610 tuning settings handler (%d)", err);
        return 0;
    }

    err = settings_load_subtree(TUNING_SETTINGS_SUBTREE);
    if (err) {
        LOG_ERR("Failed to load PMW3610 tuning (%d)", err);
    }

    return 0;
}

SYS_INIT(pmw3610_tuning_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

static int tuning_save(void) {
    int err = k_work_submit(&tuning_save_work);

    return err < 0 ? err : 0;
}

#else /* !PMW3610_TUNING_PERSISTENCE */

static int tuning_save(void) { return -ENOTSUP; }

#endif /* PMW3610_TUNING_PERSISTENCE */

//////// Self-reporting typeout //////////

/* One press or one release per tick, so a character takes twice this. */
#define TYPEOUT_STEP_MS 10
#define TYPEOUT_BUF_SIZE 48

static char typeout_buf[TYPEOUT_BUF_SIZE];
static size_t typeout_len;
static size_t typeout_pos;
static bool typeout_held;
static bool typeout_active;

/* US layout, unshifted characters only. */
static uint32_t typeout_keycode(char c) {
    if (c >= 'A' && c <= 'Z') {
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_A + (c - 'A'));
    }

    if (c >= '1' && c <= '9') {
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_1_AND_EXCLAMATION + (c - '1'));
    }

    switch (c) {
    case '0':
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_0_AND_RIGHT_PARENTHESIS);
    case '=':
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_EQUAL_AND_PLUS);
    case ' ':
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_SPACEBAR);
    case '[':
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_LEFT_BRACKET_AND_LEFT_BRACE);
    case ']':
        return ZMK_HID_USAGE(HID_USAGE_KEY, HID_USAGE_KEY_KEYBOARD_RIGHT_BRACKET_AND_RIGHT_BRACE);
    default:
        return 0;
    }
}

static void typeout_work_handler(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(typeout_work, typeout_work_handler);

static void typeout_work_handler(struct k_work *work) {
    if (typeout_pos >= typeout_len) {
        typeout_active = false;
        return;
    }

    uint32_t keycode = typeout_keycode(typeout_buf[typeout_pos]);
    if (keycode == 0) {
        typeout_pos++;
    } else {
        typeout_held = !typeout_held;
        raise_zmk_keycode_state_changed_from_encoded(keycode, typeout_held, k_uptime_get());
        if (!typeout_held) {
            typeout_pos++;
        }
    }

    k_work_schedule(&typeout_work, K_MSEC(TYPEOUT_STEP_MS));
}

static int tuning_report(void) {
    /* typeout_buf is handed to the work item, so a second report may only start
     * once the previous one released its last key. */
    if (typeout_active) {
        return -EBUSY;
    }

    int len = snprintk(typeout_buf, sizeof(typeout_buf), "CPI%u D%u =%u TO%u TH%u ST%u %s",
                       pmw3610_tuning_state.cpi, pmw3610_tuning_state.cpi_dividor,
                       pmw3610_tuning_state.cpi / pmw3610_tuning_state.cpi_dividor,
                       pmw3610_tuning_state.automouse_timeout_ms,
                       pmw3610_tuning_state.movement_threshold, pmw3610_tuning_state.scroll_tick,
                       tuning_persisted ? "[S]" : "[U]");
    if (len < 0) {
        return len;
    }

    typeout_len = MIN((size_t)len, sizeof(typeout_buf) - 1);
    typeout_pos = 0;
    typeout_held = false;
    typeout_active = true;

    k_work_schedule(&typeout_work, K_NO_WAIT);

    return 0;
}

//////// Actions //////////

int pmw3610_tuning_run_action(uint32_t action) {
    switch (action) {
    case PMW3610_TUNE_CPI_UP:
    case PMW3610_TUNE_CPI_DOWN:
        pmw3610_tuning_state.cpi =
            step_clamped(pmw3610_tuning_state.cpi,
                         action == PMW3610_TUNE_CPI_UP ? TUNING_CPI_STEP : -TUNING_CPI_STEP,
                         TUNING_CPI_MIN, TUNING_CPI_MAX);
        pmw3610_tuning_refresh_cpi();
        break;

    case PMW3610_TUNE_DIV_UP:
    case PMW3610_TUNE_DIV_DOWN:
        pmw3610_tuning_state.cpi_dividor =
            step_clamped(pmw3610_tuning_state.cpi_dividor,
                         action == PMW3610_TUNE_DIV_UP ? TUNING_DIV_STEP : -TUNING_DIV_STEP,
                         TUNING_DIV_MIN, TUNING_DIV_MAX);
        break;

    case PMW3610_TUNE_TIMEOUT_UP:
    case PMW3610_TUNE_TIMEOUT_DOWN:
        pmw3610_tuning_state.automouse_timeout_ms = step_clamped(
            pmw3610_tuning_state.automouse_timeout_ms,
            action == PMW3610_TUNE_TIMEOUT_UP ? TUNING_TIMEOUT_STEP : -TUNING_TIMEOUT_STEP,
            TUNING_TIMEOUT_MIN, TUNING_TIMEOUT_MAX);
        break;

    case PMW3610_TUNE_THRESHOLD_UP:
    case PMW3610_TUNE_THRESHOLD_DOWN:
        pmw3610_tuning_state.movement_threshold = step_clamped(
            pmw3610_tuning_state.movement_threshold,
            action == PMW3610_TUNE_THRESHOLD_UP ? TUNING_THRESHOLD_STEP : -TUNING_THRESHOLD_STEP,
            TUNING_THRESHOLD_MIN, TUNING_THRESHOLD_MAX);
        break;

    case PMW3610_TUNE_SCROLL_TICK_UP:
    case PMW3610_TUNE_SCROLL_TICK_DOWN:
        pmw3610_tuning_state.scroll_tick =
            step_clamped(pmw3610_tuning_state.scroll_tick,
                         action == PMW3610_TUNE_SCROLL_TICK_UP ? TUNING_SCROLL_TICK_STEP
                                                               : -TUNING_SCROLL_TICK_STEP,
                         TUNING_SCROLL_TICK_MIN, TUNING_SCROLL_TICK_MAX);
        break;

    case PMW3610_TUNE_SAVE:
        return tuning_save();

    case PMW3610_TUNE_RESET:
        pmw3610_tuning_state = tuning_defaults;
        tuning_persisted = false;
        pmw3610_tuning_refresh_cpi();
        tuning_log("reset");
        return 0;

    case PMW3610_TUNE_REPORT:
        return tuning_report();

    default:
        LOG_ERR("Unknown PMW3610 tuning action %u", action);
        return -EINVAL;
    }

    tuning_persisted = false;
    tuning_log("changed");

    return 0;
}

/*
 * Copyright (c) 2025 The ZMK Contributors
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT zmk_behavior_pmw3610_tune

#include <zephyr/device.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "pmw3610_tuning.h"

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(pmw3610, CONFIG_INPUT_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static const struct behavior_parameter_value_metadata param_values[] = {
    {
        .display_name = "CPI Up",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_CPI_UP,
    },
    {
        .display_name = "CPI Down",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_CPI_DOWN,
    },
    {
        .display_name = "Dividor Up",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_DIV_UP,
    },
    {
        .display_name = "Dividor Down",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_DIV_DOWN,
    },
    {
        .display_name = "Automouse Timeout Up",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_TIMEOUT_UP,
    },
    {
        .display_name = "Automouse Timeout Down",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_TIMEOUT_DOWN,
    },
    {
        .display_name = "Movement Threshold Up",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_THRESHOLD_UP,
    },
    {
        .display_name = "Movement Threshold Down",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_THRESHOLD_DOWN,
    },
    {
        .display_name = "Scroll Tick Up",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_SCROLL_TICK_UP,
    },
    {
        .display_name = "Scroll Tick Down",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_SCROLL_TICK_DOWN,
    },
    {
        .display_name = "Save",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_SAVE,
    },
    {
        .display_name = "Reset",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_RESET,
    },
    {
        .display_name = "Report",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
        .value = PMW3610_TUNE_REPORT,
    },
};

static const struct behavior_parameter_metadata_set param_metadata_set[] = {{
    .param1_values = param_values,
    .param1_values_len = ARRAY_SIZE(param_values),
}};

static const struct behavior_parameter_metadata metadata = {
    .sets_len = ARRAY_SIZE(param_metadata_set),
    .sets = param_metadata_set,
};

#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static int on_keymap_binding_pressed(struct zmk_behavior_binding *binding,
                                     struct zmk_behavior_binding_event event) {
    LOG_DBG("position %d action %d", event.position, binding->param1);

    int err = pmw3610_tuning_run_action(binding->param1);
    if (err) {
        LOG_ERR("PMW3610 tuning action %d failed (%d)", binding->param1, err);
    }

    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_keymap_binding_released(struct zmk_behavior_binding *binding,
                                      struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api behavior_pmw3610_tune_driver_api = {
    .binding_pressed = on_keymap_binding_pressed,
    .binding_released = on_keymap_binding_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &metadata,
#endif // IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
};

#define PMW3610_TUNE_INST(n)                                                                       \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,                                   \
                            &behavior_pmw3610_tune_driver_api);

DT_INST_FOREACH_STATUS_OKAY(PMW3610_TUNE_INST)

#endif // DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

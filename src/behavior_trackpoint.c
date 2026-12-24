/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// &tp: pointing stick on, off, toggle and recalibrate from a key

#define DT_DRV_COMPAT rethink_behavior_trackpoint

#include <zephyr/device.h>
#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include <dt-bindings/rethink/trackpoint.h>
#include <rethink/trackpoint.h>

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int tp_pressed(struct zmk_behavior_binding *binding,
                      struct zmk_behavior_binding_event event) {
    int err = rethink_tp_request(binding->param1);

    return err ? err : ZMK_BEHAVIOR_OPAQUE;
}

static int tp_released(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
// Names for ZMK Studio
static const struct behavior_parameter_value_metadata tp_values[] = {
    {.display_name = "On/Off",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_TOG},
    {.display_name = "On",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_ON},
    {.display_name = "Off",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_OFF},
    {.display_name = "Recalibrate",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_RECAL},
    {.display_name = "Middle Button: Scroll/Plain",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_SCROLL_TOG},
    {.display_name = "Press-to-Select On/Off",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_PTS_TOG},
    {.display_name = "Report Rate Up",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_RATE_UP},
    {.display_name = "Report Rate Down",
     .type = BEHAVIOR_PARAMETER_VALUE_TYPE_VALUE,
     .value = TP_RATE_DN},
};

static const struct behavior_parameter_metadata_set tp_set = {
    .param1_values = tp_values,
    .param1_values_len = ARRAY_SIZE(tp_values),
};

static const struct behavior_parameter_metadata tp_metadata = {.sets_len = 1, .sets = &tp_set};
#endif

static const struct behavior_driver_api tp_api = {
    .binding_pressed = tp_pressed,
    .binding_released = tp_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &tp_metadata,
#endif
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL,
                        CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &tp_api);

#endif

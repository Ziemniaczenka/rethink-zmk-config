/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// The settings (include/rethink/settings.h) over ZMK Studio's RPC, as the
// custom subsystem "rethink__settings" (patches/zmk/0006, proto/rethink/
// settings.proto). Everything needs the keyboard unlocked, as the keymap does.

#include <pb_decode.h>
#include <pb_encode.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zmk/studio/core.h>
#include <zmk/studio/custom.h>
#include <zmk/workqueue.h>

#include <proto/rethink/settings.pb.h>

#include <rethink/settings.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

static struct zmk_rpc_custom_subsystem_meta settings_meta = {
    ZMK_RPC_CUSTOM_SUBSYSTEM_UI_URLS(),
    .security = ZMK_STUDIO_RPC_HANDLER_SECURED,
};

ZMK_RPC_CUSTOM_SUBSYSTEM(rethink__settings, &settings_meta, settings_handle_request);
ZMK_RPC_CUSTOM_SUBSYSTEM_RESPONSE_BUFFER(rethink__settings, rethink_settings_Response);

// A setting's id: its place among all of them. NULL past the last.
static const struct rethink_settings_group *find(uint32_t id, size_t *i) {
    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        if (id < g->count) {
            *i = id;
            return g;
        }
        id -= g->count;
    }
    return NULL;
}

static uint32_t first_id(const struct rethink_settings_group *group) {
    uint32_t id = 0;

    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        if (g == group) {
            break;
        }
        id += g->count;
    }
    return id;
}

static bool encode_text(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    const char *text = *arg;

    return !text || (pb_encode_tag_for_field(stream, field) &&
                     pb_encode_string(stream, (const pb_byte_t *)text, strlen(text)));
}

#define TEXT(_s) {.funcs.encode = encode_text, .arg = (void *)(_s)}

static bool encode_choices(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    const struct rethink_setting *s = *arg;

    for (size_t i = 0; i < s->choices_count; i++) {
        rethink_settings_Choice choice = {
            .value = s->choices[i].value,
            .label = TEXT(s->choices[i].label),
        };

        if (!pb_encode_tag_for_field(stream, field) ||
            !pb_encode_submessage(stream, rethink_settings_Choice_fields, &choice)) {
            return false;
        }
    }
    return true;
}

static rethink_settings_Type type_of(const struct rethink_setting *s) {
    switch (s->type) {
    case RETHINK_SETTING_BOOL:
        return rethink_settings_Type_BOOL;
    case RETHINK_SETTING_CHOICE:
        return rethink_settings_Type_CHOICE;
    default:
        return rethink_settings_Type_INT;
    }
}

static bool encode_settings(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    const struct rethink_settings_group *g = *arg;
    uint32_t id = first_id(g);

    for (size_t i = 0; i < g->count; i++) {
        const struct rethink_setting *s = &g->settings[i];
        rethink_settings_Setting msg = {
            .id = id + i,
            .key = TEXT(s->key),
            .name = TEXT(s->name),
            .help = TEXT(s->help),
            .warning = TEXT(s->warning),
            .unit = TEXT(s->unit),
            .type = type_of(s),
            .has_value = true,
            .value = rethink_setting_get(g, i),
            .default_value = s->def,
            .min = s->min,
            .max = s->max,
            .choices = {.funcs.encode = encode_choices, .arg = (void *)s},
            .advanced = s->advanced,
        };

        if (!pb_encode_tag_for_field(stream, field) ||
            !pb_encode_submessage(stream, rethink_settings_Setting_fields, &msg)) {
            return false;
        }
    }
    return true;
}

static bool encode_groups(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        rethink_settings_Group msg = {
            .key = TEXT(g->key),
            .name = TEXT(g->name),
            .settings = {.funcs.encode = encode_settings, .arg = (void *)g},
        };

        if (!pb_encode_tag_for_field(stream, field) ||
            !pb_encode_submessage(stream, rethink_settings_Group_fields, &msg)) {
            return false;
        }
    }
    return true;
}

// What Studio was last told
static atomic_t told_unsaved;

static bool unsaved_now(void) {
    bool unsaved = rethink_settings_unsaved();

    atomic_set(&told_unsaved, unsaved);
    return unsaved;
}

// The values as Studio knows them once it has the answer
static void told_all(void) {
    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        for (size_t i = 0; i < g->count; i++) {
            atomic_set(&g->states[i].told, rethink_setting_get(g, i));
        }
    }
}

static void handle_set(const rethink_settings_SetRequest *req, rethink_settings_SetResponse *resp) {
    size_t i;
    const struct rethink_settings_group *g = find(req->id, &i);

    if (!g) {
        resp->result = rethink_settings_SetResponse_Result_NOT_FOUND;
        return;
    }

    // Before the change, whose notification would only repeat the answer
    int32_t before = atomic_set(&g->states[i].told, req->value);

    if (rethink_setting_set(g, i, req->value, RETHINK_SETTING_TRY)) {
        atomic_set(&g->states[i].told, before);
        resp->result = rethink_settings_SetResponse_Result_INVALID;
    }
    resp->value = rethink_setting_get(g, i);
    resp->unsaved_changes = unsaved_now();
}

static bool settings_handle_request(const zmk_custom_CallRequest *raw, pb_callback_t *encode) {
    rethink_settings_Request req = rethink_settings_Request_init_zero;
    pb_istream_t stream = pb_istream_from_buffer(raw->payload.bytes, raw->payload.size);

    if (!pb_decode(&stream, rethink_settings_Request_fields, &req)) {
        LOG_WRN("Settings request not understood");
        return false;
    }

    rethink_settings_Response *resp =
        ZMK_RPC_CUSTOM_SUBSYSTEM_RESPONSE_BUFFER_ALLOCATE(rethink__settings, encode);

    switch (req.which_request_type) {
    case rethink_settings_Request_list_tag:
        told_all();
        resp->which_response_type = rethink_settings_Response_list_tag;
        resp->response_type.list.groups.funcs.encode = encode_groups;
        resp->response_type.list.unsaved_changes = unsaved_now();
        return true;
    case rethink_settings_Request_set_tag:
        resp->which_response_type = rethink_settings_Response_set_tag;
        handle_set(&req.request_type.set, &resp->response_type.set);
        return true;
    case rethink_settings_Request_save_tag:
        resp->which_response_type = rethink_settings_Response_save_tag;
        resp->response_type.save = rethink_settings_save() == 0;
        return true;
    case rethink_settings_Request_discard_tag:
        rethink_settings_discard();
        resp->which_response_type = rethink_settings_Response_discard_tag;
        resp->response_type.discard = true;
        return true;
    default:
        return false;
    }
}

static bool encode_notification(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    return zmk_rpc_custom_subsystem_encode_response_payload(
        stream, field, rethink_settings_Notification_fields, *arg);
}

static uint8_t subsystem_index(void) {
    struct zmk_rpc_custom_subsystem *self = &zmk_rpc_custom_subsystem_rethink__settings;

    STRUCT_SECTION_START_EXTERN(zmk_rpc_custom_subsystem);
    return self - STRUCT_SECTION_START(zmk_rpc_custom_subsystem);
}

static void notify(rethink_settings_Notification *n) {
    raise_zmk_studio_custom_notification((struct zmk_studio_custom_notification){
        .subsystem_index = subsystem_index(),
        .encode_payload = {.funcs.encode = encode_notification, .arg = n},
    });
}

// What changed since Studio was last told: by a key, the shell, a discard or a
// reset. On the low priority work queue: a message this deep takes some 1.6 KB
// of stack (170 bytes per level), nearly all the system work queue has.
static void tell_studio(struct k_work *work) {
    if (zmk_studio_core_get_lock_state() != ZMK_STUDIO_CORE_LOCK_STATE_UNLOCKED) {
        return;
    }

    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        for (size_t i = 0; i < g->count; i++) {
            int32_t value = rethink_setting_get(g, i);

            if (atomic_set(&g->states[i].told, value) == value) {
                continue;
            }

            rethink_settings_Notification n = {
                .which_notification_type = rethink_settings_Notification_changed_tag,
                .notification_type.changed = {.id = first_id(g) + i, .value = value},
            };
            notify(&n);
        }
    }

    bool unsaved = rethink_settings_unsaved();

    if (atomic_set(&told_unsaved, unsaved) != unsaved) {
        rethink_settings_Notification n = {
            .which_notification_type = rethink_settings_Notification_unsaved_changes_tag,
            .notification_type.unsaved_changes = unsaved,
        };
        notify(&n);
    }
}

static K_WORK_DEFINE(tell_work, tell_studio);

static void changed(void) { k_work_submit_to_queue(zmk_workqueue_lowprio_work_q(), &tell_work); }

static int settings_subsystem_init(void) {
    rethink_settings_observe(changed);
    return 0;
}

SYS_INIT(settings_subsystem_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

// Studio's "Restore Stock Settings"
static int reset_all(void) { return rethink_settings_reset(NULL); }

ZMK_RPC_SUBSYSTEM_SETTINGS_RESET(rethink_settings, reset_all);

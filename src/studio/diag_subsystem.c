/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// The diagnostics (diag_groups.c) over ZMK Studio's RPC, as the custom
// subsystem "rethink__diag" (patches/zmk/0006, proto/rethink/diag.proto). Needs
// the keyboard unlocked, as the keymap does.

#include <stdarg.h>
#include <string.h>

#include <pb_decode.h>
#include <pb_encode.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include <zmk/studio/core.h>
#include <zmk/studio/custom.h>

#include <proto/rethink/diag.pb.h>

#include "diag.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

static struct zmk_rpc_custom_subsystem_meta diag_meta = {
    ZMK_RPC_CUSTOM_SUBSYSTEM_UI_URLS(),
    .security = ZMK_STUDIO_RPC_HANDLER_SECURED,
};

ZMK_RPC_CUSTOM_SUBSYSTEM(rethink__diag, &diag_meta, diag_handle_request);
ZMK_RPC_CUSTOM_SUBSYSTEM_RESPONSE_BUFFER(rethink__diag, rethink_diag_Response);

// Every group's rows, written before the answer is encoded: that runs over
// them several times (for the sizes first) and has to find the same each time
struct row {
    const char *name;
    bool warning;
    char value[107];
};

#define ROWS 64
#define GROUPS 8

static struct row rows[ROWS];
static size_t row_count;
// Where each group's rows end
static size_t row_end[GROUPS];

void diag_row(const char *name, bool warning, const char *fmt, ...) {
    va_list args;

    if (row_count >= ROWS) {
        LOG_WRN("No room for the diagnostics row %s", name);
        return;
    }

    struct row *r = &rows[row_count++];

    r->name = name;
    r->warning = warning;
    va_start(args, fmt);
    vsnprintk(r->value, sizeof(r->value), fmt, args);
    va_end(args);
}

static void read_all(void) {
    row_count = 0;
    for (size_t g = 0; g < diag_group_count; g++) {
        diag_groups[g].read();
        row_end[g] = row_count;
    }
}

static bool encode_text(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    const char *text = *arg;

    return !text || (pb_encode_tag_for_field(stream, field) &&
                     pb_encode_string(stream, (const pb_byte_t *)text, strlen(text)));
}

#define TEXT(_s) {.funcs.encode = encode_text, .arg = (void *)(_s)}

static bool encode_rows(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    size_t g = (const struct diag_group *)*arg - diag_groups;

    for (size_t i = g ? row_end[g - 1] : 0; i < row_end[g]; i++) {
        rethink_diag_Row msg = {
            .name = TEXT(rows[i].name),
            .value = TEXT(rows[i].value),
            .level = rows[i].warning ? rethink_diag_Level_WARNING : rethink_diag_Level_INFO,
        };

        if (!pb_encode_tag_for_field(stream, field) ||
            !pb_encode_submessage(stream, rethink_diag_Row_fields, &msg)) {
            return false;
        }
    }
    return true;
}

// An action's id: its place among all of them. NULL past the last.
static const struct diag_action *find_action(uint32_t id) {
    for (size_t g = 0; g < diag_group_count; g++) {
        if (id < diag_groups[g].action_count) {
            return &diag_groups[g].actions[id];
        }
        id -= diag_groups[g].action_count;
    }
    return NULL;
}

// Which of the actions are ready, a bit for each id: as the rows, the same for
// the whole answer
static uint32_t ready;

static void read_ready(void) {
    const struct diag_action *a;

    ready = 0;
    for (uint32_t id = 0; id < 32 && (a = find_action(id)); id++) {
        WRITE_BIT(ready, id, !a->ready || a->ready());
    }
}

static bool encode_actions(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    const struct diag_group *group = *arg;
    uint32_t id = 0;

    for (const struct diag_group *g = diag_groups; g < group; g++) {
        id += g->action_count;
    }
    for (size_t i = 0; i < group->action_count; i++, id++) {
        rethink_diag_Action msg = {
            .id = id,
            .name = TEXT(group->actions[i].name),
            .help = TEXT(group->actions[i].help),
            .disabled = !(ready & BIT(id)),
        };

        if (!pb_encode_tag_for_field(stream, field) ||
            !pb_encode_submessage(stream, rethink_diag_Action_fields, &msg)) {
            return false;
        }
    }
    return true;
}

static bool encode_groups(pb_ostream_t *stream, const pb_field_t *field, void *const *arg) {
    for (const struct diag_group *g = diag_groups; g < diag_groups + diag_group_count; g++) {
        rethink_diag_Group msg = {
            .key = TEXT(g->key),
            .name = TEXT(g->name),
            .rows = {.funcs.encode = encode_rows, .arg = (void *)g},
            .actions = {.funcs.encode = encode_actions, .arg = (void *)g},
        };

        if (!pb_encode_tag_for_field(stream, field) ||
            !pb_encode_submessage(stream, rethink_diag_Group_fields, &msg)) {
            return false;
        }
    }
    return true;
}

static const char *run(uint32_t id) {
    const struct diag_action *a = find_action(id);

    if (!a) {
        return "This firmware has no such action";
    }
    if (a->ready && !a->ready()) {
        return "Not now";
    }
    return a->run();
}

static bool diag_handle_request(const zmk_custom_CallRequest *raw, pb_callback_t *encode) {
    rethink_diag_Request req = rethink_diag_Request_init_zero;
    pb_istream_t stream = pb_istream_from_buffer(raw->payload.bytes, raw->payload.size);

    if (!pb_decode(&stream, rethink_diag_Request_fields, &req)) {
        LOG_WRN("Diagnostics request not understood");
        return false;
    }

    rethink_diag_Response *resp =
        ZMK_RPC_CUSTOM_SUBSYSTEM_RESPONSE_BUFFER_ALLOCATE(rethink__diag, encode);

    switch (req.which_request_type) {
    case rethink_diag_Request_read_tag:
        read_all();
        read_ready();
        resp->which_response_type = rethink_diag_Response_read_tag;
        resp->response_type.read.groups.funcs.encode = encode_groups;
        resp->response_type.read.busy = diag_busy();
        return true;
    case rethink_diag_Request_run_tag:
        resp->which_response_type = rethink_diag_Response_run_tag;
        resp->response_type.run.error = (pb_callback_t)TEXT(run(req.request_type.run));
        return true;
    default:
        return false;
    }
}

static int diag_init(void) {
    __ASSERT(diag_group_count <= GROUPS, "Too many groups");
    return 0;
}

SYS_INIT(diag_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);

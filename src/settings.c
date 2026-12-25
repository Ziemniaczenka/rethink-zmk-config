/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

// The settings' registry: values, limits and flash (include/rethink/settings.h)

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include <rethink/settings.h>

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define ROOT "rethink"
#define SAVE_DELAY K_SECONDS(3)

#define FOREACH_SETTING(_group, _i)                                                                \
    STRUCT_SECTION_FOREACH(rethink_settings_group, _group)                                         \
    for (size_t _i = 0; _i < _group->count; _i++)

static void (*observe)(void);
// Two threads saving at once would each write half of the other's
static K_MUTEX_DEFINE(flash_lock);

void rethink_settings_observe(void (*observer)(void)) { observe = observer; }

static void announce(void) {
    if (observe) {
        observe();
    }
}

static bool valid(const struct rethink_setting *s, int32_t value) {
    switch (s->type) {
    case RETHINK_SETTING_BOOL:
        return value == 0 || value == 1;
    case RETHINK_SETTING_CHOICE:
        for (size_t i = 0; i < s->choices_count; i++) {
            if (s->choices[i].value == value) {
                return true;
            }
        }
        return false;
    default:
        return value >= s->min && value <= s->max;
    }
}

// Before the drivers start and settings_load() runs. A default outside the
// limits can only be a mistake in the table, but shouldn't go unseen.
static int defaults_init(void) {
    FOREACH_SETTING(g, i) {
        const struct rethink_setting *s = &g->settings[i];

        if (!valid(s, s->def)) {
            LOG_ERR("Default of %s/%s is out of its own range: %d", g->key, s->key, s->def);
        }
        atomic_set(&g->states[i].value, s->def);
        atomic_set(&g->states[i].saved, s->def);
        atomic_set(&g->states[i].told, s->def);
    }
    return 0;
}

SYS_INIT(defaults_init, PRE_KERNEL_1, 0);

// A setting at its default is deleted, so a new firmware's default applies.
// force: also without a change, for a value saved under an older default.
static int save_one(const struct rethink_settings_group *g, size_t i, bool force) {
    const struct rethink_setting *s = &g->settings[i];
    int32_t value = rethink_setting_get(g, i);
    char key[48];
    int err = 0;

    if (!force && atomic_get(&g->states[i].saved) == value) {
        return 0;
    }

    snprintf(key, sizeof(key), ROOT "/%s/%s", g->key, s->key);
    if (IS_ENABLED(CONFIG_SETTINGS)) {
        err = value == s->def ? settings_delete(key) : settings_save_one(key, &value, sizeof(value));
    }
    if (err && err != -ENOENT) {
        LOG_ERR("Failed to save %s (%d)", key, err);
        return err;
    }
    atomic_set(&g->states[i].saved, value);
    return 0;
}

// Settings changed by a key or the shell, one bit each per group; the others
// wait for Studio's Save
#define MAX_GROUPS 8
static atomic_t to_keep[MAX_GROUPS];

static size_t group_index(const struct rethink_settings_group *group) {
    STRUCT_SECTION_START_EXTERN(rethink_settings_group);
    return group - STRUCT_SECTION_START(rethink_settings_group);
}

static void keep_changed(struct k_work *work) {
    k_mutex_lock(&flash_lock, K_FOREVER);
    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        atomic_val_t mask = atomic_clear(&to_keep[group_index(g)]);

        for (size_t i = 0; i < g->count; i++) {
            if (mask & BIT(i)) {
                save_one(g, i, false);
            }
        }
    }
    k_mutex_unlock(&flash_lock);
    announce();
}

static K_WORK_DELAYABLE_DEFINE(keep_work, keep_changed);

static int limits_init(void) {
    int groups;

    STRUCT_SECTION_COUNT(rethink_settings_group, &groups);
    __ASSERT(groups <= MAX_GROUPS, "MAX_GROUPS in settings.c");
    STRUCT_SECTION_FOREACH(rethink_settings_group, g) {
        __ASSERT(g->count <= 32, "One bit per setting in to_keep");
    }
    return 0;
}

SYS_INIT(limits_init, APPLICATION, 0);

static void set_value(const struct rethink_settings_group *g, size_t i, int32_t value) {
    if (atomic_set(&g->states[i].value, value) != value && g->changed) {
        g->changed(i);
    }
}

int rethink_setting_set(const struct rethink_settings_group *group, size_t i, int32_t value,
                        enum rethink_setting_keep keep) {
    if (i >= group->count || !valid(&group->settings[i], value)) {
        return -EINVAL;
    }

    if (rethink_setting_get(group, i) != value) {
        LOG_INF("%s/%s %d", group->key, group->settings[i].key, value);
    }
    set_value(group, i, value);
    if (keep == RETHINK_SETTING_KEEP) {
        atomic_or(&to_keep[group_index(group)], BIT(i));
        k_work_reschedule(&keep_work, SAVE_DELAY);
    }
    announce();
    return 0;
}

int rethink_settings_reset(const struct rethink_settings_group *group) {
    int ret = 0;

    k_mutex_lock(&flash_lock, K_FOREVER);
    FOREACH_SETTING(g, i) {
        if (group && g != group) {
            continue;
        }
        set_value(g, i, g->settings[i].def);
        int err = save_one(g, i, true);
        ret = ret ? ret : err;
    }
    k_mutex_unlock(&flash_lock);
    announce();
    return ret;
}

int rethink_settings_save(void) {
    int ret = 0;

    k_mutex_lock(&flash_lock, K_FOREVER);
    FOREACH_SETTING(g, i) {
        int err = save_one(g, i, false);
        ret = ret ? ret : err;
    }
    k_mutex_unlock(&flash_lock);
    announce();
    return ret;
}

void rethink_settings_discard(void) {
    FOREACH_SETTING(g, i) { set_value(g, i, atomic_get(&g->states[i].saved)); }
    announce();
}

bool rethink_settings_unsaved(void) {
    FOREACH_SETTING(g, i) {
        if (rethink_setting_get(g, i) != atomic_get(&g->states[i].saved)) {
            return true;
        }
    }
    return false;
}

#if IS_ENABLED(CONFIG_SETTINGS)
// "<group>/<setting>". Anything else is an old firmware's, or read elsewhere
// ("rethink/power/starts"): ignored, as an error would be logged at each start.
static int load_one(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    FOREACH_SETTING(g, i) {
        const char *rest;
        const char *end;
        int32_t value;

        if (!settings_name_steq(name, g->key, &rest) || !rest ||
            !settings_name_steq(rest, g->settings[i].key, &end) || end) {
            continue;
        }
        if (len != sizeof(value) || read_cb(cb_arg, &value, sizeof(value)) != sizeof(value)) {
            return -EINVAL;
        }
        if (!valid(&g->settings[i], value)) {
            LOG_WRN("Saved %s %d out of range: default %d", name, value, g->settings[i].def);
            return 0;
        }
        atomic_set(&g->states[i].value, value);
        atomic_set(&g->states[i].saved, value);
        return 0;
    }
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(rethink_settings, ROOT, NULL, load_one, NULL, NULL);
#endif

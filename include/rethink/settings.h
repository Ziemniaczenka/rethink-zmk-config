/*
 * Copyright (c) 2026 Ziemniaczenka
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/sys/atomic.h>
#include <zephyr/sys/iterable_sections.h>
#include <zephyr/sys/util.h>

// Settings changed while the keyboard runs (src/settings.c). A driver describes
// its own in a group; the registry keeps the values, checks them, saves them
// and shows them to ZMK Studio (src/studio/settings_subsystem.c), which draws
// its page from the descriptions. A new setting is one entry in its driver's
// table: nothing to change here, in the messages or in Studio.
//
// Every value is an int32_t. A driver reads it where it uses it, or gets told
// through the group's changed().

enum rethink_setting_type {
    RETHINK_SETTING_INT,
    // 0 or 1
    RETHINK_SETTING_BOOL,
    // One of choices[]
    RETHINK_SETTING_CHOICE,
};

struct rethink_setting_choice {
    int32_t value;
    // NULL: the value itself
    const char *label;
};

struct rethink_setting {
    // Within the group; the name in flash and in the shell, so it stays as it
    // is once released
    const char *key;
    const char *name;
    // One sentence, or NULL
    const char *help;
    // What can go wrong with it, or NULL: Studio shows it so that it is seen
    const char *warning;
    // NULL for none
    const char *unit;
    enum rethink_setting_type type;
    // Kconfig's value. Not saved, so a new firmware's default applies to
    // whoever didn't change it.
    int32_t def;
    int32_t min;
    int32_t max;
    // What a CHOICE can be; for an INT, names of some values
    // (RETHINK_SETTING_ZERO_IS)
    const struct rethink_setting_choice *choices;
    uint8_t choices_count;
    // For the few who know what it does: Studio folds these away
    bool advanced;
};

// An INT whose 0 means something else than none of its unit: "Never", "Off"
#define RETHINK_SETTING_ZERO_IS(_label)                                                            \
    .choices = (const struct rethink_setting_choice[]){{0, _label}}, .choices_count = 1

struct rethink_setting_state {
    atomic_t value;
    // In flash (the default if nothing is)
    atomic_t saved;
    // Last told to ZMK Studio
    atomic_t told;
};

struct rethink_settings_group {
    // Flash: "rethink/<key>/<setting's key>"
    const char *key;
    const char *name;
    const struct rethink_setting *settings;
    struct rethink_setting_state *states;
    uint8_t count;
    // A value changed, from the thread that changed it (Studio's, the shell's,
    // a key's work queue): short, or hand it on. Not for the values loaded at
    // boot. NULL if the driver reads the value anyway.
    void (*changed)(size_t setting);
};

// The page shows the groups in the order of their _id, so these have a number
#define RETHINK_SETTINGS_GROUP_DEFINE(_id, _key, _name, _settings, _changed)                       \
    static struct rethink_setting_state _id##_states[ARRAY_SIZE(_settings)];                       \
    const STRUCT_SECTION_ITERABLE(rethink_settings_group, _id) = {                                 \
        .key = _key,                                                                               \
        .name = _name,                                                                             \
        .settings = _settings,                                                                     \
        .states = _id##_states,                                                                    \
        .count = ARRAY_SIZE(_settings),                                                            \
        .changed = _changed,                                                                       \
    }

static inline int32_t rethink_setting_get(const struct rethink_settings_group *group, size_t i) {
    return atomic_get(&group->states[i].value);
}

enum rethink_setting_keep {
    // Until the next start, unless rethink_settings_save() comes: ZMK Studio,
    // whose Save button is for the keymap and the settings together
    RETHINK_SETTING_TRY,
    // Saved a few seconds after the last change: keys and the shell
    RETHINK_SETTING_KEEP,
};

// In effect at once. -EINVAL out of range or not one of the choices.
int rethink_setting_set(const struct rethink_settings_group *group, size_t i, int32_t value,
                        enum rethink_setting_keep keep);

// The group's settings back to their defaults, deleted from flash; every
// group's for NULL
int rethink_settings_reset(const struct rethink_settings_group *group);

// Everything not saved yet to flash, or back to what is in flash
int rethink_settings_save(void);
void rethink_settings_discard(void);
bool rethink_settings_unsaved(void);

// The one observer, ZMK Studio's subsystem: called after any change, from the
// thread that made it
void rethink_settings_observe(void (*observer)(void));

/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t ENV_NAMES = 4;
constexpr size_t ENV_STEPS = 64;
constexpr size_t ENV_VALUE = 80;

typedef struct {
    char name[RULES_NAME];
    char value[ENV_VALUE + 1];
    bool set;
} env_slot_t;

void rules_put(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

static void env_value(rules_run_t *run, char *value, bool edge)
{
    size_t len = 2 + rules_below(run, ENV_VALUE - 1);
    size_t at = rules_below(run, len - 1);

    for (size_t i = 0; i < len; i++)
        value[i] = (char)(' ' + rules_below(run, '~' - ' ' + 1));
    if (edge) {
        value[at] = '\\';
        value[at + 1] = '"';
    }
    value[len] = '\0';
}

static int64_t env_matches(const env_slot_t *slot)
{
    char *got = os_env_get(slot->name);
    int64_t same = 0;

    if (!slot->set)
        same = got == nullptr;
    else
        same = got && got != slot->value && !strcmp(got, slot->value);
    free(got);
    return (same);
}

static void env_step(rules_run_t *run, env_slot_t *slot, size_t step,
    bool *skipped)
{
    bool set = step == 0 || rules_below(run, 3) != 0;
    bool skip = run->cut && !*skipped && set && step >= ENV_STEPS / 2;

    if (set)
        env_value(run, slot->value, step == 0);
    if (set && strchr(slot->value, ' '))
        rules_reach(run, 1);
    if (!set)
        rules_reach(run, 2);
    if (set && step == 0 && strstr(slot->value, "\\\""))
        rules_reach(run, 0);
    *skipped = *skipped || skip;
    if (!skip)
        rules_put(slot->name, set ? slot->value : nullptr);
    slot->set = set;
    for (size_t i = 0; set && slot->value[i]; i++)
        rules_took(run, (unsigned char)slot->value[i]);
    rules_expect(run, "a variable that os_env_get gives as the model",
        env_matches(slot), 1);
}

void rules_check_environment(rules_run_t *run)
{
    env_slot_t slots[ENV_NAMES] = {};
    bool skipped = false;

    for (size_t i = 0; i < ENV_NAMES; i++) {
        snprintf(slots[i].name, sizeof(slots[i].name),
            "MOSL_RULE_%" PRIu64 "_%zu", rules_turn(run), i);
        rules_put(slots[i].name, nullptr);
    }
    for (size_t step = 0; step < ENV_STEPS; step++)
        env_step(run, &slots[rules_below(run, ENV_NAMES)], step,
            &skipped);
    for (size_t i = 0; i < ENV_NAMES; i++)
        rules_put(slots[i].name, nullptr);
}

/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rows.h"
#include "rules.h"

constexpr uint64_t BASIS = 0xCBF2'9CE4'8422'2325;
constexpr uint64_t PRIME = 0x100'0000'01B3;
constexpr uint64_t GOLDEN = 0x9E37'79B9'7F4A'7C15;

static const char USAGE[] = "usage: rules <seeds>, and each row is "
    "<folder> <rule> [cut]\n";

static const char *seeds;

static const rules_rule_t RULES[] = {
    {"names", rules_check_names, true},
    {"flags", rules_check_flags, true},
    {"sizes", rules_check_sizes, true},
    {"clock", rules_check_clock, false},
    {"order", rules_check_order, true},
    {"scale", rules_check_scale, false},
    {"streams", rules_check_streams, false},
    {"wrap", rules_check_wrap, false},
    {"environment", rules_check_environment, true},
    {"datagrams", rules_check_datagrams, false},
    {"connections", rules_check_connections, false},
    {"process", rules_check_process, true},
    {"memory", rules_check_memory, true},
    {"lock", rules_check_lock, true},
};

uint64_t rules_next(rules_run_t *run)
{
    uint64_t z = run->state + GOLDEN;

    run->state = z;
    z = (z ^ (z >> 30)) * 0xBF58'476D'1CE4'E5B9;
    z = (z ^ (z >> 27)) * 0x94D0'49BB'1331'11EB;
    return (z ^ (z >> 31));
}

uint64_t rules_start(uint64_t seed)
{
    rules_run_t run = {.state = seed};

    return (rules_next(&run));
}

void rules_check_streams(rules_run_t *run)
{
    uint64_t next = run->seed + 1;
    rules_run_t a = {.state = run->cut ? run->seed * GOLDEN + 1
        : rules_start(run->seed)};
    rules_run_t b = {.state = run->cut ? next * GOLDEN + 1
        : rules_start(next)};
    uint64_t first[4];
    uint64_t one = 0;
    int64_t shared = 0;

    for (int i = 0; i < 4; i++)
        first[i] = rules_next(&a);
    for (int i = 0; i < 4; i++) {
        one = rules_next(&b);
        for (int j = 0; j < 4; j++)
            shared += one == first[j];
    }
    rules_expect(run, "a first draw that the next seed shares", shared, 0);
}

uint64_t rules_below(rules_run_t *run, uint64_t bound)
{
    return (rules_next(run) % bound);
}

void rules_mix(rules_run_t *run, int64_t value)
{
    uint64_t bits = (uint64_t)value;

    for (int i = 0; i < 8; i++) {
        run->digest = (run->digest ^ (bits & 0xFF)) * PRIME;
        bits >>= 8;
    }
}

bool rules_expect(rules_run_t *run, const char *what, int64_t got,
    int64_t want)
{
    rules_mix(run, got);
    if (got == want)
        return (true);
    run->broken++;
    if (run->broken <= RULES_TOLD)
        printf("seed %" PRIu64 ": %s: %s: %" PRId64 ", and the rule gives %"
            PRId64 "\n", run->seed, run->rule, what, got, want);
    return (false);
}

void rules_join(char *path, const char *folder, const char *name)
{
    snprintf(path, RULES_PATH, "%s/%s", folder, name);
}

void rules_fill(rules_run_t *run, char *bytes, size_t len)
{
    for (size_t i = 0; i < len; i++)
        bytes[i] = (char)rules_next(run);
}

static uint64_t check_once(const rules_rule_t *rule, rules_run_t *run,
    const char *base, const char *mark)
{
    char folder[RULES_PATH];

    snprintf(folder, sizeof(folder), "%s/%s_%" PRIu64 "%s", base, rule->name,
        run->seed, mark);
    run->folder = folder;
    run->state = rules_start(run->seed);
    run->digest = BASIS;
    if (os_folder_make(folder))
        rules_expect(run, "a folder of the seed", -1, 0);
    else
        rule->check(run);
    run->folder = nullptr;
    return (run->digest);
}

static bool check_seed(const rules_rule_t *rule, rules_run_t *run,
    const char *base)
{
    uint64_t first;

    run->broken = 0;
    first = check_once(rule, run, base, "");
    if (rule->digest && !run->broken
        && check_once(rule, run, base, "_again") != first)
        rules_expect(run, "a second run of the seed gives its digest", 0, 1);
    return (run->broken == 0);
}

static void tell(const rules_rule_t *rule, const uint64_t *counts,
    uint64_t total)
{
    if (counts[1])
        printf("%s: broken in %" PRIu64 " of %" PRIu64 " seeds\n",
            rule->name, counts[1], counts[0]);
    else if (rule->digest)
        printf("%s: holds for %" PRIu64 " seeds, digest %016" PRIx64 "\n",
            rule->name, counts[0], total);
    else
        printf("%s: holds for %" PRIu64 " seeds\n", rule->name, counts[0]);
}

static int check_rule(const rules_rule_t *rule, char *folder, bool cut)
{
    FILE *file = fopen(seeds, "r");
    rules_run_t run = {.rule = rule->name, .cut = cut};
    uint64_t total = BASIS;
    uint64_t counts[2] = {0, 0};

    if (!file)
        return (printf("%s", USAGE), 2);
    while (fscanf(file, "%" SCNu64, &run.seed) == 1) {
        counts[0]++;
        counts[1] += !check_seed(rule, &run, folder);
        total = (total ^ run.digest) * PRIME;
    }
    if (!feof(file))
        counts[0] = 0;
    fclose(file);
    if (!counts[0])
        return (printf("%s", USAGE), 2);
    tell(rule, counts, total);
    return (0);
}

static int run(int argc, char **argv)
{
    bool cut = argc == 4 && !strcmp(argv[3], "cut");

    if (argc != 3 && !cut)
        return (printf("%s", USAGE), 2);
    for (size_t i = 0; i < sizeof(RULES) / sizeof(RULES[0]); i++) {
        if (!strcmp(argv[2], RULES[i].name))
            return (check_rule(&RULES[i], argv[1], cut));
    }
    return (printf("%s", USAGE), 2);
}

int main(int argc, char **argv)
{
    if (argc > 2 && !strcmp(argv[1], "child"))
        return (rules_child(argc, argv));
    if (argc != 2)
        return (printf("%s", USAGE), 2);
    seeds = argv[1];
    return (rows_run(run));
}

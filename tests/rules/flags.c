/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>

#include "rules.h"

constexpr uint32_t FILE_KNOWN = OS_FILE_EXECUTABLE | OS_FILE_DURABLE;
constexpr uint32_t MOVE_KNOWN = OS_MOVE_DURABLE;

static uint32_t make_bad(rules_run_t *run, uint32_t known, uint32_t width)
{
    uint64_t edge = rules_below(run, 4);
    uint32_t bits = (uint32_t)rules_next(run);

    if (rules_turn(run) % 4 < 2)
        edge = rules_turn(run) % 4;
    rules_reach(run, (unsigned)(edge < 2 ? edge : 2));

    if (edge == 0)
        bits = (uint32_t)1 << width;
    if (edge == 1)
        bits = (uint32_t)1 << 31;
    if (!(bits & ~known))
        bits |= (uint32_t)1 << (width + rules_below(run, 32 - width));
    rules_mix(run, bits);
    return (bits);
}

static uint32_t make_kind(rules_run_t *run)
{
    uint64_t edge = rules_below(run, 8);
    uint32_t kind = 0;

    if (rules_turn(run) % 8 < 3)
        edge = rules_turn(run) % 8;
    rules_reach(run, (unsigned)(edge < 3 ? 3 + edge : 6));

    if (edge == 1)
        kind = OS_FOLDER_LOCAL + 1;
    if (edge == 2)
        kind = UINT32_MAX;
    if (edge > 2)
        kind = OS_FOLDER_LOCAL + 1 + rules_below(run, UINT32_MAX - 2);
    rules_mix(run, kind);
    return (kind);
}

static void check_write(rules_run_t *run)
{
    uint32_t bad = make_bad(run, FILE_KNOWN, 2);
    char path[RULES_PATH];

    rules_join(path, run->folder, "w");
    rules_expect(run, "a write with a bit that is no flag", os_file_write(path,
        "rule", 4, run->cut ? bad & FILE_KNOWN : bad), -1);
    rules_expect(run, "the entry of the refused write", os_path_entry(path),
        0);
}

static void check_move(rules_run_t *run)
{
    uint32_t bad = make_bad(run, MOVE_KNOWN, 1);
    char from[RULES_PATH];
    char to[RULES_PATH];

    rules_join(from, run->folder, "a");
    rules_join(to, run->folder, "b");
    rules_expect(run, "a write", os_file_write(from, "rule", 4, 0), 0);
    rules_expect(run, "a move with a bit that is no flag", os_path_move(from,
        to, run->cut ? bad & MOVE_KNOWN : bad), -1);
    rules_expect(run, "the entry from", os_path_entry(from), 1);
    rules_expect(run, "the entry to", os_path_entry(to), 0);
}

static void check_kind(rules_run_t *run)
{
    uint32_t kind = make_kind(run);
    char *base = os_folder_base(run->cut ? OS_FOLDER_USER : kind);

    rules_expect(run, "a base folder of a kind that is not known",
        base != nullptr, 0);
    free(base);
}

void rules_check_flags(rules_run_t *run)
{
    check_write(run);
    check_move(run);
    check_kind(run);
}

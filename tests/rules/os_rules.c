/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>

#include "rules.h"

constexpr size_t PAGE = 4096;
constexpr uint64_t PAGES_MOST = 64;

static char mark(size_t at, uint64_t salt)
{
    return ((char)(at * 31 + salt));
}

static size_t count_zero(const char *bytes, size_t from, size_t to)
{
    size_t zero = 0;

    for (size_t i = from; i < to; i++)
        zero += bytes[i] == 0;
    return (zero);
}

static size_t count_kept(char *bytes, size_t from, size_t to, uint64_t salt)
{
    size_t kept = 0;

    for (size_t i = from; i < to; i++)
        bytes[i] = mark(i, salt);
    for (size_t i = from; i < to; i++)
        kept += bytes[i] == mark(i, salt);
    return (kept);
}

static void check_grow(rules_run_t *run, char *base, size_t commit,
    size_t reserve, uint64_t salt)
{
    size_t more = commit + PAGE * rules_below(run,
        (reserve - commit) / PAGE + 1);
    size_t kept = 0;

    rules_expect(run, "an os_commit inside the reservation",
        os_commit(base, more), 0);
    rules_expect(run, "the zero bytes of the new commit",
        (int64_t)count_zero(base, commit, more), (int64_t)(more - commit));
    for (size_t i = 0; i < commit; i++)
        kept += base[i] == mark(i, salt);
    rules_expect(run, "the bytes kept over the new commit", (int64_t)kept,
        (int64_t)commit);
    rules_expect(run, "the written bytes of the new commit",
        (int64_t)count_kept(base, commit, more, salt), (int64_t)(more - commit));
}

void rules_check_memory(rules_run_t *run)
{
    size_t reserve = PAGE * (1 + rules_below(run, PAGES_MOST));
    size_t commit = PAGE * (1 + rules_below(run, reserve / PAGE));
    uint64_t salt = rules_next(run);
    char *base = os_reserve(reserve, commit);

    rules_mix(run, (int64_t)reserve);
    rules_mix(run, (int64_t)commit);
    if (!rules_expect(run, "a reservation", base != nullptr, 1))
        return;
    if (run->cut)
        base[rules_below(run, commit)] = 1;
    rules_expect(run, "the zero bytes of the first commit",
        (int64_t)count_zero(base, 0, commit), (int64_t)commit);
    rules_expect(run, "the written bytes of the first commit",
        (int64_t)count_kept(base, 0, commit, salt), (int64_t)commit);
    check_grow(run, base, commit, reserve, salt);
    os_release(base, reserve);
}

/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>

#include "sweep.h"
#include "rules.h"

constexpr size_t PAGE = 4096;
constexpr uint64_t PAGES_MOST = 64;
constexpr size_t LOCK_FILES = 3;
constexpr uint64_t LOCK_STEPS = 32;
#ifdef _WIN32
static const char LOCK_CALL[] = "_locking";
#else
static const char LOCK_CALL[] = "flock";
#endif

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

static int take(rules_run_t *run, const char *path, os_lock_t **lock,
    uint64_t refuse)
{
    int got = 0;

    if (refuse == 1)
        sweep_refuse("malloc", 1);
    if (refuse == 2)
        sweep_refuse(LOCK_CALL, 1);
    got = os_lock(path, lock);
    sweep_plan("");
    rules_mix(run, got);
    return (got);
}

static void step_lock(rules_run_t *run, char paths[][RULES_PATH],
    os_lock_t **locks, uint64_t step)
{
    size_t at = rules_below(run, LOCK_FILES);
    uint64_t refuse = step ? rules_below(run, 6) : 1 + rules_below(run, 2);
    os_lock_t *other = nullptr;

    if (refuse > 2)
        refuse = 0;
    if (run->cut && refuse)
        refuse = 3;
    if (locks[at] && rules_below(run, 2)) {
        os_unlock(locks[at]);
        locks[at] = nullptr;
    } else if (locks[at]) {
        rules_expect(run, "an os_lock of a held file",
            take(run, paths[at], &other, 0), 1);
        rules_expect(run, "the handle of a refused lock", other != nullptr, 0);
    } else if (refuse) {
        rules_expect(run, "an os_lock with a refused call",
            take(run, paths[at], &locks[at], refuse), -1);
        rules_expect(run, "the handle of a refused lock",
            locks[at] != nullptr, 0);
        os_unlock(locks[at]);
        locks[at] = nullptr;
    } else
        rules_expect(run, "an os_lock of a free file",
            take(run, paths[at], &locks[at], 0), 0);
}

void rules_check_lock(rules_run_t *run)
{
    char paths[LOCK_FILES][RULES_PATH];
    char name[RULES_NAME];
    os_lock_t *locks[LOCK_FILES] = {};
    os_lock_t *none = nullptr;

    for (size_t i = 0; i < LOCK_FILES; i++) {
        snprintf(name, sizeof(name), "%zu.lock", i);
        rules_join(paths[i], run->folder, name);
    }
    for (uint64_t step = 0; step < LOCK_STEPS; step++)
        step_lock(run, paths, locks, step);
    rules_join(name, run->folder, "none/x.lock");
    rules_expect(run, "an os_lock of a file that does not open",
        take(run, name, &none, 0), -1);
    rules_expect(run, "the handle of a lock that does not open",
        none != nullptr, 0);
    for (size_t i = 0; i < LOCK_FILES; i++)
        os_unlock(locks[i]);
}

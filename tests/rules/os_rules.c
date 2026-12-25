/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <unistd.h>
#endif
#include <stdio.h>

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

// A page is open when a read and a write of it succeed. The probe asks the
// system, so a page that is not committed fails the claim, not the program.
#ifdef _WIN32
static bool page_open(char *page)
{
    MEMORY_BASIC_INFORMATION info;

    return (VirtualQuery(page, &info, sizeof(info)) == sizeof(info)
        && info.State == MEM_COMMIT && info.Protect == PAGE_READWRITE);
}
#else
static bool page_open(char *page)
{
    int ends[2];
    bool open = false;

    if (pipe(ends))
        return (false);
    open = write(ends[1], page, 1) == 1 && read(ends[0], page, 1) == 1;
    close(ends[0]);
    close(ends[1]);
    return (open);
}
#endif

static int64_t count_open(char *base, size_t from, size_t to)
{
    int64_t open = 0;

    for (size_t at = from; at < to; at += PAGE)
        open += page_open(base + at);
    return (open);
}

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

    if (rules_turn(run) % 4 == 1 || rules_turn(run) % 8 == 2)
        more = commit;
    rules_reach(run, more == commit ? 1 : 2);
    rules_expect(run, "an os_commit inside the reservation",
        os_commit(base, more), 0);
    if (!rules_expect(run, "the open pages of the new commit",
        count_open(base, commit, more), (int64_t)((more - commit) / PAGE)))
        return;
    rules_expect(run, "the zero bytes of the new commit",
        (int64_t)count_zero(base, commit, more), (int64_t)(more - commit));
    for (size_t i = 0; i < commit; i++)
        kept += base[i] == mark(i, salt);
    rules_expect(run, "the bytes kept over the new commit", (int64_t)kept,
        (int64_t)commit);
    rules_expect(run, "the written bytes of the new commit",
        (int64_t)count_kept(base, commit, more, salt),
        (int64_t)(more - commit));
}

void rules_check_memory(rules_run_t *run)
{
    size_t reserve = PAGE * (1 + rules_below(run, PAGES_MOST));
    size_t drawn = PAGE * (1 + rules_below(run, reserve / PAGE));
    size_t commit = rules_turn(run) % 4 == 0 ? reserve : drawn;

    if (rules_turn(run) % 4 == 2)
        commit = 0;
    uint64_t salt = rules_next(run);
    char *base = os_reserve(reserve, commit);

    rules_mix(run, (int64_t)reserve);
    rules_mix(run, (int64_t)commit);
    if (commit == reserve)
        rules_reach(run, 0);
    if (!commit)
        rules_reach(run, 3);
    if (!rules_expect(run, "a reservation", base != nullptr, 1))
        return;
    if (!rules_expect(run, "the open pages of the first commit",
        count_open(base, 0, commit), (int64_t)(commit / PAGE))) {
        os_release(base, reserve);
        return;
    }
    if (run->cut && commit)
        base[rules_below(run, commit)] = 1;
    rules_expect(run, "the zero bytes of the first commit",
        (int64_t)count_zero(base, 0, commit), (int64_t)commit);
    rules_expect(run, "the written bytes of the first commit",
        (int64_t)count_kept(base, 0, commit, salt), (int64_t)commit);
    check_grow(run, base, commit, reserve, salt);
    os_release(base, reserve);
    rules_expect(run, "the open pages after the release", count_open(base, 0,
        reserve), 0);
}

static int take(rules_run_t *run, const char *path, os_lock_t **lock,
    uint64_t refuse)
{
    int got = 0;

    if (refuse == 1)
        rules_refuse("malloc", 1);
    if (refuse == 2)
        rules_refuse(LOCK_CALL, 1);
    got = os_lock(path, lock);
    rules_plan("");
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
        rules_reach(run, 0);
        os_unlock(locks[at]);
        locks[at] = nullptr;
    } else if (locks[at]) {
        rules_reach(run, 1);
        rules_expect(run, "an os_lock of a held file",
            take(run, paths[at], &other, 0), 1);
        rules_expect(run, "the handle of a refused lock", other != nullptr, 0);
    } else if (refuse) {
        rules_reach(run, refuse == 2 ? 3 : 2);
        rules_expect(run, "an os_lock with a refused call",
            take(run, paths[at], &locks[at], refuse), -1);
        rules_expect(run, "the handle of a refused lock",
            locks[at] != nullptr, 0);
        os_unlock(locks[at]);
        locks[at] = nullptr;
    } else {
        rules_reach(run, 4);
        rules_expect(run, "an os_lock of a free file",
            take(run, paths[at], &locks[at], 0), 0);
    }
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

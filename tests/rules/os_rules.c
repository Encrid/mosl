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

    if (run->seed % 4 == 1)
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
        (int64_t)count_kept(base, commit, more, salt), (int64_t)(more - commit));
}

void rules_check_memory(rules_run_t *run)
{
    size_t reserve = PAGE * (1 + rules_below(run, PAGES_MOST));
    size_t drawn = PAGE * (1 + rules_below(run, reserve / PAGE));
    size_t commit = run->seed % 4 == 0 ? reserve : drawn;
    uint64_t salt = rules_next(run);
    char *base = os_reserve(reserve, commit);

    rules_mix(run, (int64_t)reserve);
    rules_mix(run, (int64_t)commit);
    if (commit == reserve)
        rules_reach(run, 0);
    if (!rules_expect(run, "a reservation", base != nullptr, 1))
        return;
    if (!rules_expect(run, "the open pages of the first commit",
        count_open(base, 0, commit), (int64_t)(commit / PAGE))) {
        os_release(base, reserve);
        return;
    }
    if (run->cut)
        base[rules_below(run, commit)] = 1;
    rules_expect(run, "the zero bytes of the first commit",
        (int64_t)count_zero(base, 0, commit), (int64_t)commit);
    rules_expect(run, "the written bytes of the first commit",
        (int64_t)count_kept(base, 0, commit, salt), (int64_t)commit);
    check_grow(run, base, commit, reserve, salt);
    os_release(base, reserve);
}

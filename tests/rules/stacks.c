/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifdef _WIN32
    #define WIN32_LEAN_AND_MEAN
    #include <windows.h>
#else
    #include <sys/resource.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr size_t FRAME = 1024;
constexpr size_t LAST = 4096;
constexpr size_t SLACK = 65536;
constexpr size_t MAIN_MOST = 1 << 30;
constexpr size_t STACK_UNIT = 65536;
constexpr uint64_t LITTLE = 4096;
#ifndef _WIN32
constexpr rlim_t MAIN_LIMIT = 8 << 20;
#endif
constexpr size_t RESERVED = 1 << 20;
constexpr unsigned TRIES = 4;
constexpr int64_t USED = 5;
#ifdef _WIN32
constexpr ULONG LEAST = 8192;
constexpr ULONG GUARANTEE = 32768;
#endif

typedef struct {
    size_t size;
    bool enough;
} deep_t;

static size_t read_left(void)
{
    size_t left = 0;

    for (unsigned i = 0; i < TRIES && !left; i++)
        left = os_thread_stack_left();
    return (left);
}

static unsigned go_deep(unsigned depth)
{
    volatile unsigned char frame[FRAME];

    for (size_t i = 0; i < FRAME; i++)
        frame[i] = (unsigned char)depth;
    if (os_thread_stack_left() < LAST)
        return (frame[0]);
    return (go_deep(depth + 1) + frame[FRAME - 1]);
}

// On Windows, a larger guarantee takes its bytes from the count.
#ifdef _WIN32
static bool is_lowered(void)
{
    ULONG kept = 0;
    ULONG more = GUARANTEE;
    size_t left = os_thread_stack_left();

    SetThreadStackGuarantee(&kept);
    if (kept < LEAST)
        kept = LEAST;
    if (!SetThreadStackGuarantee(&more))
        return (false);
    return (left - os_thread_stack_left() == GUARANTEE - kept);
}

#else
static bool is_lowered(void)
{
    return (true);
}

#endif

static void run_deep(void *arg)
{
    deep_t *deep = arg;
    size_t left = read_left();

    deep->enough = left + SLACK > deep->size && left < deep->size + MAIN_MOST
        && is_lowered();
    if (deep->enough)
        go_deep(0);
}

static int use_thread(size_t size)
{
    deep_t deep = {.size = size};
    os_thread_t *t = os_thread_start(run_deep, &deep, size);

    if (!t)
        return (3);
    os_thread_join(t);
    return (deep.enough ? (int)USED : 4);
}

static void set_ran(void *arg)
{
    *(bool *)arg = true;
}

// The least stack of the system is larger than these sizes.
static void check_little(rules_run_t *run)
{
    bool ran = false;
    os_thread_t *t = os_thread_start(set_ran, &ran, 1 + rules_below(run,
        LITTLE));

    if (rules_expect(run, "a thread with a little stack", t != nullptr, 1)) {
        os_thread_join(t);
        rules_expect(run, "the run of a thread with a little stack", ran, 1);
    }
}

static int use_main(void)
{
    size_t left = read_left();

    if (!left || left > MAIN_MOST)
        return (4);
    go_deep(0);
    return ((int)USED);
}

static int touch(size_t commit, size_t at)
{
    void *range = os_reserve(RESERVED, commit);
    volatile char *base = range;
    bool held = false;

    if (!base)
        return (3);
    base[at] = 1;
    held = base[at] == 1;
    os_release(range, RESERVED);
    return (held ? (int)USED : 4);
}

int rules_deep(int argc, char **argv)
{
    size_t size = argc > 3 ? strtoull(argv[3], nullptr, 10) : 0;

#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
    if (argc == 5)
        return (touch(size, strtoull(argv[4], nullptr, 10)));
    return (size ? use_thread(size) : use_main());
}

static int64_t run_child(rules_run_t *run, size_t size, const size_t *at)
{
    char *self = os_get_program_path();
    char first[32];
    char second[32];
    const char *argv[] = {self, "child", "deep", first, at ? second : nullptr,
        nullptr};
    int64_t status = -1000;
    os_process_t *p;

    snprintf(first, sizeof(first), "%zu", size);
    snprintf(second, sizeof(second), "%zu", at ? *at : 0);
    p = self ? os_process_start(&(os_process_start_t){.argv = argv}) : nullptr;
    free(self);
    if (p)
        rules_expect(run, "the wait for the child", os_process_wait(p,
            OS_FOREVER, &status), 0);
    os_process_free(p);
    return (status);
}

// A child gets the limit of this process, so its first stack has an end.
#ifdef _WIN32
static void limit_stack(void)
{
}
#else
static void limit_stack(void)
{
    struct rlimit limit = {};

    if (getrlimit(RLIMIT_STACK, &limit) || limit.rlim_cur <= MAIN_LIMIT)
        return;
    limit.rlim_cur = MAIN_LIMIT;
    setrlimit(RLIMIT_STACK, &limit);
}
#endif

// The commit ends at a multiple of 64 KiB, which each system takes as whole
// pages.
void rules_check_stacks(rules_run_t *run)
{
    size_t size = (4 + rules_below(run, 61)) * STACK_UNIT;
    size_t commit = (1 + rules_below(run, RESERVED / STACK_UNIT - 1))
        * STACK_UNIT;
    size_t in = commit - 1 - rules_below(run, STACK_UNIT);
    size_t past = run->cut ? in : commit + rules_below(run, STACK_UNIT);

    limit_stack();
    check_little(run);
    rules_took(run, size);
    rules_took(run, in);
    rules_took(run, past);
    rules_expect(run, "the use of the stack of a thread",
        run_child(run, size, nullptr), USED);
    rules_expect(run, "the use of the stack of the first thread",
        run_child(run, 0, nullptr), USED);
    rules_expect(run, "a touch in the commit", run_child(run, commit, &in),
        USED);
    rules_expect(run, "a touch past the commit ends the process",
        run_child(run, commit, &past) != USED, 1);
}

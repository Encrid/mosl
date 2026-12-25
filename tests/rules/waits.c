/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifndef _WIN32
    #include <dlfcn.h>
    #include <stdatomic.h>
    #include <time.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rules.h"

constexpr uint64_t WAIT_MOST = 3'000'000;
constexpr uint64_t STEP_MOST = 1000;
constexpr uint64_t FAR = 20 * OS_SECOND;
constexpr uint64_t HOUR = 3600;
constexpr int BROKEN = 1;

typedef struct {
    os_event_t *e;
    os_event_t *pause;
    uint64_t after;
} setter_t;

// The wall clock of this process goes this count of seconds behind the clock
// of the system. The rule sets it only while no other thread runs.
static int64_t behind;

#ifndef _WIN32
typedef int (*clock_call_t)(clockid_t, struct timespec *);

static clock_call_t get_clock_call(void)
{
    static _Atomic(void *) kept;
    void *found = atomic_load(&kept);
    clock_call_t call;

    if (!found) {
        found = dlsym(RTLD_NEXT, "clock_gettime");
        atomic_store(&kept, found);
    }
    memcpy(&call, &found, sizeof(call));
    return (call);
}

int clock_gettime(clockid_t clock, struct timespec *now)
{
    int result = get_clock_call()(clock, now);

    if (clock == CLOCK_REALTIME)
        now->tv_sec -= behind;
    return (result);
}
#endif

static bool is_short(os_event_t *e, uint64_t nanos)
{
    uint64_t start = os_get_now();

    os_event_wait(e, nanos);
    return (os_get_now() - start < nanos);
}

// The memory of an event with a set can go to a new event, which has none.
static os_event_t *create_after_set(void)
{
    os_event_t *e = os_event_create();

    if (e)
        os_event_set(e);
    os_event_free(e);
    return (os_event_create());
}

int rules_brief(int argc, char **argv)
{
    os_event_t *e = os_event_create();
    uint64_t nanos = argc == 4 ? strtoull(argv[3], nullptr, 10) : 0;
    bool broken = !e || is_short(e, nanos);

    os_event_free(e);
    return (broken ? BROKEN : 0);
}

// The first wait of a process has the timer of the system as the process gets
// it.
static void check_first(rules_run_t *run)
{
    char *self = os_get_program_path();
    char nanos[24];
    const char *argv[] = {self, "child", "brief", nanos, nullptr};
    int64_t status = -1;
    os_process_t *p;

    snprintf(nanos, sizeof(nanos), "%u", (unsigned)rules_below(run,
        OS_SECOND / 1000));
    p = self ? os_process_start(&(os_process_start_t){.argv = argv}) : nullptr;
    if (p)
        rules_expect(run, "the wait for the child", os_process_wait(p,
            OS_FOREVER, &status), 0);
    rules_expect(run, "the first wait of a process", status, 0);
    os_process_free(p);
    free(self);
}

static void check_step(rules_run_t *run)
{
    uint64_t least = UINT64_MAX;
    uint64_t before;
    uint64_t after;

    for (unsigned i = 0; i < STEP_MOST; i++) {
        before = os_get_now();
        after = os_get_now();
        while (after == before)
            after = os_get_now();
        if (after - before < least)
            least = after - before;
    }
    rules_expect(run, "the step of the clock is below 1000 ns", least
        < STEP_MOST, 1);
}

static void set_late(void *arg)
{
    setter_t *s = arg;

    os_event_wait(s->pause, s->after);
    os_event_set(s->e);
}

// A wait leaves the processor to other threads: a wait that ends by its time,
// and a long one that a set ends.
#ifdef _WIN32
static void check_sleep(rules_run_t *, setter_t *)
{
}
#else
constexpr uint64_t SLEEP = 4 * WAIT_MOST;
constexpr unsigned SLEEPS = 3;

// The thread starts after the first wait, because a set ends only 1 wait.
static bool is_asleep(rules_run_t *run, setter_t *s)
{
    clock_t start = clock();
    os_thread_t *t;

    os_event_wait(s->e, WAIT_MOST);
    t = os_thread_start(set_late, s, RULES_STACK);
    if (!rules_expect(run, "a thread that sets late", t != nullptr, 1))
        return (false);
    os_event_wait(s->e, FAR);
    start = clock() - start;
    os_thread_join(t);
    return ((uint64_t)start * (OS_SECOND / CLOCKS_PER_SEC) <= SLEEP / 6);
}

// A slow machine can use more time in 1 try, but not in each one.
static void check_sleep(rules_run_t *run, setter_t *s)
{
    bool asleep = false;

    s->after = SLEEP;
    for (unsigned i = 0; i < SLEEPS && !asleep && !run->broken; i++)
        asleep = is_asleep(run, s);
    rules_expect(run, "waits that leave the processor free", asleep, 1);
}
#endif

// A set ends 1 wait, also a wait that is on its way, and a wait of 0 takes a
// set too.
static void check_sets(rules_run_t *run, setter_t *s)
{
    uint64_t far = rules_below(run, 2) ? FAR : OS_FOREVER;
    uint64_t start = os_get_now();
    os_thread_t *t;

    s->after = rules_below(run, WAIT_MOST);
    t = os_thread_start(set_late, s, RULES_STACK);
    if (rules_expect(run, "a thread that sets", t != nullptr, 1)) {
        os_event_wait(s->e, far);
        rules_expect(run, "a set ends a wait that is on its way", os_get_now()
            - start < FAR, 1);
        os_thread_join(t);
    }
    rules_expect(run, "a wait after a wait that took the set",
        is_short(s->e, rules_below(run, WAIT_MOST)), 0);
    os_event_set(s->e);
    os_event_wait(s->e, 0);
    rules_expect(run, "a wait after a wait of 0 that took the set",
        is_short(s->e, rules_below(run, WAIT_MOST)), 0);
}

void rules_check_waits(rules_run_t *run)
{
    setter_t s = {.e = create_after_set(), .pause = os_event_create()};
    uint64_t count = 1 + rules_below(run, 4);

    behind = (int64_t)rules_below(run, 3) * (int64_t)HOUR - (int64_t)HOUR;
    if (rules_expect(run, "the events", s.e && s.pause, 1)) {
        for (uint64_t i = 0; i < count; i++)
            rules_expect(run, "a wait that ends before its nanoseconds",
                is_short(s.e, rules_below(run, WAIT_MOST)), 0);
        check_sleep(run, &s);
        check_sets(run, &s);
        check_step(run);
        check_first(run);
    }
    behind = 0;
    os_event_free(s.e);
    os_event_free(s.pause);
}

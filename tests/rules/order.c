/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdio.h>

#include "rules.h"

constexpr uint64_t THREADS_MOST = 6;
constexpr uint64_t FILES_MOST = 3;
constexpr uint64_t WAIT_MOST = 3'000'000;
constexpr uint64_t STEP_BACK = 1000;

static uint64_t read_now(const rules_shared_t *shared, uint64_t at)
{
    uint64_t now = os_get_now();

    return (shared->cut && at % STEP_BACK == STEP_BACK / 2 ? now - STEP_BACK
        : now);
}

static void read_clock(void *arg)
{
    rules_shared_t *shared = arg;
    uint64_t last = read_now(shared, 0);
    uint64_t now;
    bool back = false;

    for (uint64_t at = 1; at <= shared->reads; at++) {
        now = read_now(shared, at);
        back = back || now < last;
        last = now;
    }
    os_mutex_lock(shared->mutex);
    shared->back = shared->back || back;
    os_mutex_unlock(shared->mutex);
}

static void check_reads(rules_run_t *run, rules_shared_t *shared)
{
    os_thread_t *threads[THREADS_MOST] = {};
    uint64_t count = 1 + rules_below(run, 4);

    shared->reads = 1000 + rules_below(run, 20'000);
    for (uint64_t i = 0; i < count; i++)
        threads[i] = os_thread_start(read_clock, shared, RULES_STACK);
    for (uint64_t i = 0; i < count; i++) {
        rules_expect(run, "a thread that reads", threads[i] != nullptr, 1);
        if (threads[i])
            os_thread_join(threads[i]);
    }
    rules_expect(run, "a read of the clock below the read before it",
        shared->back, 0);
}

static void check_waits(rules_run_t *run, os_event_t *e)
{
    uint64_t count = 1 + rules_below(run, 4);
    uint64_t nanos;
    uint64_t start;

    for (uint64_t i = 0; i < count; i++) {
        nanos = rules_below(run, WAIT_MOST);
        start = os_get_now();
        os_event_wait(e, nanos);
        rules_expect(run, "a wait that ends before its nanoseconds",
            os_get_now() - start >= nanos, 1);
    }
}

void rules_check_clock(rules_run_t *run)
{
    rules_shared_t shared = {.mutex = os_mutex_create(), .cut = run->cut};
    os_event_t *e = os_event_create();

    if (!shared.mutex || !e)
        rules_expect(run, "a mutex and an event", -1, 0);
    else {
        check_reads(run, &shared);
        check_waits(run, e);
    }
    os_event_free(e);
    os_mutex_free(shared.mutex);
}

static int lock_cut(rules_run_t *run, const char *path, os_lock_t **lock)
{
    int status = os_lock(path, lock);

    return (run->cut && status == 1 ? 0 : status);
}

static void take_lock(rules_run_t *run, os_lock_t **held, uint64_t at)
{
    char path[RULES_PATH];
    char name[8];
    os_lock_t *lock = nullptr;
    int status;

    snprintf(name, sizeof(name), "k%u", (unsigned)at);
    rules_join(path, run->folder, name);
    status = lock_cut(run, path, &lock);
    rules_expect(run, "a lock", status, held[at] ? 1 : 0);
    rules_expect(run, "the handle of a lock", lock != nullptr, status == 0
        && !held[at]);
    if (held[at])
        os_unlock(lock);
    else
        held[at] = lock;
}

static void check_locks(rules_run_t *run)
{
    os_lock_t *held[FILES_MOST] = {};
    uint64_t files = 1 + rules_below(run, FILES_MOST);
    uint64_t steps = 8 + rules_below(run, 24);
    uint64_t at;

    for (uint64_t i = 0; i < steps; i++) {
        at = rules_below(run, files);
        if (held[at] && rules_below(run, 2)) {
            os_unlock(held[at]);
            held[at] = nullptr;
        } else
            take_lock(run, held, at);
    }
    for (uint64_t i = 0; i < FILES_MOST; i++)
        os_unlock(held[i]);
}

static void count_turns(void *arg)
{
    rules_slot_t *slot = arg;
    uint64_t count;

    slot->id = os_get_thread_id();
    os_event_set(slot->told);
    for (uint64_t i = 0; i < slot->shared->rounds; i++) {
        os_mutex_lock(slot->shared->mutex);
        count = slot->shared->count;
        slot->shared->count = count + 1;
        os_mutex_unlock(slot->shared->mutex);
    }
}

static void check_ids(rules_run_t *run, const rules_slot_t *slots,
    uint64_t count)
{
    uint64_t own = os_get_thread_id();
    bool apart = own != 0;

    for (uint64_t i = 0; i < count; i++) {
        apart = apart && slots[i].id && slots[i].id != own;
        for (uint64_t j = 0; j < i; j++)
            apart = apart && slots[i].id != slots[j].id;
    }
    rules_expect(run, "the ids of live threads are apart and not 0", apart,
        1);
}

static uint64_t start_turns(rules_slot_t *slots, os_thread_t **threads,
    uint64_t count)
{
    uint64_t started = 0;

    for (uint64_t i = 0; i < count; i++) {
        threads[i] = os_thread_start(count_turns, &slots[i], RULES_STACK);
        if (threads[i])
            os_event_wait(slots[i].told, OS_FOREVER);
        started += threads[i] != nullptr;
    }
    return (started);
}

static void check_turns(rules_run_t *run, rules_shared_t *shared,
    rules_slot_t *slots)
{
    os_thread_t *threads[THREADS_MOST] = {};
    uint64_t count = 2 + rules_below(run, THREADS_MOST - 1);
    uint64_t started;

    shared->rounds = 50 + rules_below(run, 400);
    os_mutex_lock(shared->mutex);
    started = start_turns(slots, threads, count);
    check_ids(run, slots, count);
    os_mutex_unlock(shared->mutex);
    for (uint64_t i = 0; i < count; i++) {
        if (threads[i])
            os_thread_join(threads[i]);
    }
    rules_expect(run, "the threads that started", (int64_t)started,
        (int64_t)count);
    rules_expect(run, "the turns under the mutex", (int64_t)shared->count,
        (int64_t)(started * shared->rounds));
}

static void check_event(rules_run_t *run, os_event_t *e)
{
    uint64_t nanos = 1 + rules_below(run, WAIT_MOST);
    uint64_t start = os_get_now();

    os_event_set(e);
    os_event_wait(e, OS_SECOND);
    rules_expect(run, "a set before the wait is kept",
        os_get_now() - start < OS_SECOND / 2, 1);
    start = os_get_now();
    os_event_wait(e, nanos);
    rules_expect(run, "a wait consumes the set", os_get_now() - start
        >= nanos, 1);
}

void rules_check_order(rules_run_t *run)
{
    rules_shared_t shared = {.mutex = os_mutex_create()};
    rules_slot_t slots[THREADS_MOST] = {};
    bool made = shared.mutex != nullptr;

    for (uint64_t i = 0; i < THREADS_MOST; i++) {
        slots[i] = (rules_slot_t){.shared = &shared, .told = os_event_create()};
        made = made && slots[i].told;
    }
    if (!made)
        rules_expect(run, "a mutex and the events", -1, 0);
    else {
        check_locks(run);
        check_turns(run, &shared, slots);
        check_event(run, slots[0].told);
    }
    for (uint64_t i = 0; i < THREADS_MOST; i++)
        os_event_free(slots[i].told);
    os_mutex_free(shared.mutex);
}

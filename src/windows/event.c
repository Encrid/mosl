/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>

#include "os_types.h"

#if defined(MOSL_CUT_EARLY) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_EARLY cuts a step: only a test build sets it"
#endif

constexpr uint64_t MILLISECOND = 1'000'000;

#ifdef MOSL_CUT_EARLY
constexpr uint64_t KEPT = 0;
#else
constexpr uint64_t KEPT = OS_FOREVER;
#endif

bool os_is_over(uint64_t deadline)
{
    return (os_get_now() >= (deadline & KEPT));
}

os_event_t *os_event_create(void)
{
    os_event_t *e = malloc(sizeof(*e));

    if (!e)
        return (nullptr);
    e->handle = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    if (e->handle)
        return (e);
    free(e);
    return (nullptr);
}

void os_event_free(os_event_t *e)
{
    if (!e)
        return;
    CloseHandle(e->handle);
    free(e);
}

void os_event_set(os_event_t *e)
{
    SetEvent(e->handle);
}

void os_event_wait(os_event_t *e, uint64_t nanos)
{
    uint64_t start = os_get_now();
    uint64_t gone = 0;
    uint64_t rest;
    uint64_t ms;
    DWORD wait;

    while (gone <= nanos) {
        rest = nanos - gone;
        ms = rest / MILLISECOND + (rest % MILLISECOND > 0);
        wait = ms < INFINITE ? (DWORD)ms : INFINITE;
        if (WaitForSingleObject(e->handle, wait) == WAIT_OBJECT_0)
            return;
        gone = os_get_now() - start;
    }
}

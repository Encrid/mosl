/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "os_types.h"

#if defined(MOSL_CUT_COMMIT_ZERO) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_COMMIT_ZERO cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_COMMIT_ZERO
constexpr bool COMMIT_ZERO = true;
#else
constexpr bool COMMIT_ZERO = false;
#endif

void *os_reserve(size_t reserve, size_t commit)
{
    void *base = VirtualAlloc(nullptr, reserve, MEM_RESERVE, PAGE_NOACCESS);

    if (!base)
        return (nullptr);
    if ((commit || COMMIT_ZERO)
        && !VirtualAlloc(base, commit, MEM_COMMIT, PAGE_READWRITE)) {
        VirtualFree(base, 0, MEM_RELEASE);
        return (nullptr);
    }
    return (base);
}

int os_commit(void *base, size_t bytes)
{
    return ((bytes || COMMIT_ZERO)
        && !VirtualAlloc(base, bytes, MEM_COMMIT, PAGE_READWRITE));
}

void os_release(void *base, [[maybe_unused]] size_t reserve)
{
    VirtualFree(base, 0, MEM_RELEASE);
}

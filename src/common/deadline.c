/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "os_common.h"

#if defined(MOSL_CUT_DEADLINE) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_DEADLINE cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_DEADLINE
constexpr uint64_t WRAP = 0;
#else
constexpr uint64_t WRAP = OS_FOREVER;
#endif

uint64_t os_get_deadline(uint64_t nanos)
{
    uint64_t now = os_get_now();

    if (nanos == OS_FOREVER)
        return (OS_FOREVER);
    return (nanos > OS_FOREVER - now ? WRAP : now + nanos);
}

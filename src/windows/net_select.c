/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include "os_net.h"

#if defined(MOSL_CUT_ROUND) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_ROUND cuts a step: only a test build sets it"
#endif

constexpr uint64_t MICRO = 1000;
constexpr uint64_t SECOND = OS_SECOND / MICRO;

#ifdef MOSL_CUT_ROUND
constexpr uint64_t UP = MICRO;
#else
constexpr uint64_t UP = 0;
#endif

static const struct timeval *get_time(struct timeval *time, uint64_t nanos)
{
    uint64_t micros = nanos / MICRO + (nanos % MICRO > UP);
    uint64_t seconds = micros / SECOND;

    if (nanos == OS_FOREVER)
        return (nullptr);
    time->tv_sec = seconds > OS_INT_MOST ? OS_INT_MOST : (long)seconds;
    time->tv_usec = (long)(micros % SECOND);
    return (time);
}

static int get_failure(const os_socket_t *s)
{
    int error = 0;
    int size = sizeof(error);

    if (NET_CALL(s, option_t, NET_OPTION)(s->handle, SOL_SOCKET, SO_ERROR,
        (char *)&error, &size) || error)
        return (-1);
    return (0);
}

int os_net_select(const os_socket_t *s, bool write, uint64_t nanos)
{
    fd_set chosen = {};
    fd_set failed = {};
    struct timeval time = {};
    int ready;

    chosen.fd_count = 1;
    chosen.fd_array[0] = s->handle;
    failed = chosen;
    if (write)
        ready = NET_CALL(s, select_t, NET_SELECT)(0, nullptr, &chosen,
            &failed, get_time(&time, nanos));
    else
        ready = NET_CALL(s, select_t, NET_SELECT)(0, &chosen, nullptr,
            &failed, get_time(&time, nanos));
    if (ready < 0)
        return (-1);
    if (!ready)
        return (1);
    return (get_failure(s));
}

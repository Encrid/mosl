/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <poll.h>
#include <string.h>

#include "os_net.h"
#include "os_types.h"

#if defined(MOSL_CUT_AGAIN) && !defined(MOSL_TEST_BUILD)
    #error "MOSL_CUT_AGAIN cuts a step: only a test build sets it"
#endif

#ifdef MOSL_CUT_AGAIN
constexpr bool AGAIN = false;
#else
constexpr bool AGAIN = true;
#endif

void os_net_put(struct sockaddr_in *in, const os_address_t *at)
{
    in->sin_family = AF_INET;
    memcpy(&in->sin_addr, at->ip, sizeof(at->ip));
    os_set_port(&in->sin_port, at->port);
}

void os_net_take(os_address_t *at, const struct sockaddr_in *in)
{
    *at = (os_address_t){};
    memcpy(at->ip, &in->sin_addr, sizeof(at->ip));
    at->port = (uint16_t)os_get_port(&in->sin_port);
}

int os_net_poll(const os_socket_t *s, bool write, uint64_t nanos)
{
    struct pollfd one = { .fd = s->handle, .events = write ? POLLOUT : POLLIN };
    int error = 0;
    socklen_t size = sizeof(error);
    uint64_t deadline = os_get_deadline(nanos);
    int ready = 0;

    do {
        ready = poll(&one, 1, os_get_wait(deadline));
    } while (AGAIN && ((ready < 0 && errno == EINTR)
        || (!ready && os_get_wait(deadline))));
    if (ready < 0)
        return (-1);
    if (!ready)
        return (1);
    if (getsockopt(s->handle, SOL_SOCKET, SO_ERROR, &error, &size) || error)
        return (-1);
    return (0);
}

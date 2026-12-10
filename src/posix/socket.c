/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>
#include <unistd.h>

#include "os_net.h"

int os_socket_wait(os_socket_t *s, uint64_t nanos)
{
    return (os_net_poll(s, false, nanos));
}

int os_socket_get_address(const os_socket_t *s, os_address_t *at)
{
    struct sockaddr_in in = {};
    socklen_t size = sizeof(in);

    if (getsockname(s->handle, (struct sockaddr *)&in, &size))
        return (-1);
    os_net_take(at, &in);
    return (0);
}

void os_net_end(os_socket_t *s)
{
    if (!s)
        return;
    close(s->handle);
    free(s);
}

void os_socket_close(os_socket_t *s)
{
    os_net_end(s);
}

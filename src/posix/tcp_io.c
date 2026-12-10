/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>

#include "os_net.h"

int64_t os_tcp_read(os_socket_t *s, void *room, size_t len)
{
    ssize_t got;

    errno = 0;
    got = recv(s->handle, room, len, 0);
    if (got > 0)
        return (got);
    if (got < 0 && os_net_is_waiting())
        return (0);
    return (-1);
}

int64_t os_tcp_write(os_socket_t *s, const void *bytes, size_t len)
{
    ssize_t sent;

    errno = 0;
    sent = send(s->handle, bytes, len, OS_SEND_FLAGS);
    if (sent >= 0)
        return (sent);
    return (os_net_is_waiting() ? 0 : -1);
}

int os_tcp_wait_connect(os_socket_t *s, uint64_t nanos)
{
    return (os_net_poll(s, true, nanos));
}
